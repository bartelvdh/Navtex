/* SDRplay-specific capture backend. */
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "sdrplay_api.h"
#include "sdrplay_api_dev.h"
#include "capture_sdrplay.h"
#include "iq_pipeline.h"
#include "capture_options.h"
#include "message_store.h"

///////////// NAVTEX/SITOR-B /////////////
#define NAVTEX_UPPER 518000
#define NAVTEX_LOWER 490000

//252000
#define IN_SAMPLE_RATE ((double)IQ_PIPELINE_BASE_SAMPLE_RATE)

#define H_DECIMATION_FACTOR 8

//2016000
#define H_SAMPLE_RATE (IN_SAMPLE_RATE*H_DECIMATION_FACTOR*1.0)

//504000
#define FREQ_TUNER  ((NAVTEX_UPPER+NAVTEX_LOWER)/2)


int masterInitialised = 0;
int slaveUninitialised = 0;

sdrplay_api_DeviceT *chosenDevice = NULL;

#define SDRPLAY_API_FUNCTIONS(X) \
    X(Open) \
    X(Close) \
    X(ApiVersion) \
    X(GetErrorString) \
    X(LockDeviceApi) \
    X(GetDevices) \
    X(SelectDevice) \
    X(UnlockDeviceApi) \
    X(GetDeviceParams) \
    X(Init) \
    X(Update) \
    X(Uninit) \
    X(ReleaseDevice)

#define DECLARE_SDRPLAY_FUNCTION(name) \
    __typeof__(&sdrplay_api_##name) name;

typedef struct {
    SDRPLAY_API_FUNCTIONS(DECLARE_SDRPLAY_FUNCTION)
} SdrplayApiFunctions;

#undef DECLARE_SDRPLAY_FUNCTION

static SdrplayApiFunctions sdrplay_api;
static void *sdrplay_api_library;

#define LOAD_SDRPLAY_FUNCTION(name) \
    do { \
        const char *symbol_name = "sdrplay_api_" #name; \
        dlerror(); \
        void *symbol = dlsym(sdrplay_api_library, symbol_name); \
        const char *error = dlerror(); \
        if (error != NULL) { \
            fprintf(stderr, "Unable to load SDRplay API symbol %s: %s\n", \
                    symbol_name, error); \
            goto load_failed; \
        } \
        sdrplay_api.name = (__typeof__(sdrplay_api.name))symbol; \
    } while (0)

#define sdrplay_api_Open (sdrplay_api.Open)
#define sdrplay_api_Close (sdrplay_api.Close)
#define sdrplay_api_ApiVersion (sdrplay_api.ApiVersion)
#define sdrplay_api_GetErrorString (sdrplay_api.GetErrorString)
#define sdrplay_api_LockDeviceApi (sdrplay_api.LockDeviceApi)
#define sdrplay_api_GetDevices (sdrplay_api.GetDevices)
#define sdrplay_api_SelectDevice (sdrplay_api.SelectDevice)
#define sdrplay_api_UnlockDeviceApi (sdrplay_api.UnlockDeviceApi)
#define sdrplay_api_GetDeviceParams (sdrplay_api.GetDeviceParams)
#define sdrplay_api_Init (sdrplay_api.Init)
#define sdrplay_api_Update (sdrplay_api.Update)
#define sdrplay_api_Uninit (sdrplay_api.Uninit)
#define sdrplay_api_ReleaseDevice (sdrplay_api.ReleaseDevice)

static int load_sdrplay_api(void)
{
    static const char *const library_names[] = {
        "libsdrplay_api.so.3",
        "libsdrplay_api.so",
        "/usr/local/lib/libsdrplay_api.so.3",
        "/usr/local/lib/libsdrplay_api.so"
    };
    char load_error[512] = "not found";

    for (size_t i = 0; i < sizeof(library_names) / sizeof(library_names[0]); i++) {
        dlerror();
        sdrplay_api_library = dlopen(library_names[i], RTLD_NOW | RTLD_LOCAL);
        if (sdrplay_api_library != NULL) {
            break;
        }
        const char *error = dlerror();
        snprintf(load_error, sizeof(load_error), "%s",
                 error != NULL ? error : "not found");
    }

    if (sdrplay_api_library == NULL) {
        fprintf(stderr, "SDRplay API unavailable; unable to load library: %s\n",
                load_error);
        return -1;
    }

#define LOAD_FUNCTION(name) LOAD_SDRPLAY_FUNCTION(name);
    SDRPLAY_API_FUNCTIONS(LOAD_FUNCTION)
#undef LOAD_FUNCTION

    return 0;

load_failed:
    memset(&sdrplay_api, 0, sizeof(sdrplay_api));
    if (dlclose(sdrplay_api_library) != 0) {
        const char *error = dlerror();
        fprintf(stderr, "Unable to close incomplete SDRplay API library: %s\n",
                error != NULL ? error : "unknown error");
    }
    sdrplay_api_library = NULL;
    return -1;
}

static void unload_sdrplay_api(void)
{
    memset(&sdrplay_api, 0, sizeof(sdrplay_api));
    if (dlclose(sdrplay_api_library) != 0) {
        const char *error = dlerror();
        fprintf(stderr, "Unable to close SDRplay API library: %s\n",
                error != NULL ? error : "unknown error");
    }
    sdrplay_api_library = NULL;
}

static const char *sdrplay_device_type(unsigned char hardware_version,
                                       char *unknown_type, size_t unknown_type_size)
{
    switch (hardware_version) {
    case SDRPLAY_RSP1A_ID:
        return "rsp1a";
    case SDRPLAY_RSP1B_ID:
        return "rsp1b";
    case SDRPLAY_RSP2_ID:
        return "rsp2";
    case SDRPLAY_RSPdx_ID:
        return "rspdx";
    case SDRPLAY_RSPdxR2_ID:
        return "rspdxr2";
    case SDRPLAY_RSPduo_ID:
        return "rspduo";
    default:
        snprintf(unknown_type, unknown_type_size, "sdrplay-%u",
                 (unsigned int)hardware_version);
        return unknown_type;
    }
}

int refresh_sdrplay_devices(void)
{
    sdrplay_api_DeviceT devices[6];
    sdrplay_api_ErrT error;
    unsigned int device_count = 0;
    int locked = 0;
    int result = -1;

    if (load_sdrplay_api() != 0) {
        return -1;
    }
    if ((error = sdrplay_api_Open()) != sdrplay_api_Success) {
        fprintf(stderr, "Unable to open SDRplay API for device discovery: %s\n",
                sdrplay_api_GetErrorString(error));
        goto cleanup;
    }

    sdrplay_api_LockDeviceApi();
    locked = 1;
    error = sdrplay_api_GetDevices(devices, &device_count,
                                   sizeof(devices) / sizeof(devices[0]));
    sdrplay_api_UnlockDeviceApi();
    locked = 0;
    if (error != sdrplay_api_Success) {
        fprintf(stderr, "Unable to enumerate SDRplay devices: %s\n",
                sdrplay_api_GetErrorString(error));
        goto close_api;
    }

    ReceiverDevice inventory[6] = {0};
    if (device_count > sizeof(devices) / sizeof(devices[0])) {
        device_count = sizeof(devices) / sizeof(devices[0]);
    }
    for (unsigned int i = 0; i < device_count; i++) {
        char unknown_type[32];
        snprintf(inventory[i].brand, sizeof(inventory[i].brand), "%s", "SDRplay");
        snprintf(inventory[i].type, sizeof(inventory[i].type), "%s",
                 sdrplay_device_type(devices[i].hwVer, unknown_type,
                                     sizeof(unknown_type)));
        snprintf(inventory[i].serial, sizeof(inventory[i].serial), "%s",
                 devices[i].SerNo);
    }
    result = replace_devices_for_brand("SDRplay", inventory, device_count);

close_api:
    if (locked) {
        sdrplay_api_UnlockDeviceApi();
    }
    sdrplay_api_Close();
cleanup:
    unload_sdrplay_api();
    return result;
}

void StreamACallback(short *xi, short *xq, sdrplay_api_StreamCbParamsT *params, unsigned int numSamples, unsigned int reset, void *cbContext)
{
    (void)params;
    (void)reset;
    (void)cbContext;
    iq_pipeline_submit(xi, xq, numSamples);
}

void StreamBCallback(short *xi, short *xq, sdrplay_api_StreamCbParamsT *params, unsigned int numSamples, unsigned int reset, void *cbContext)
{
    (void)xi;
    (void)xq;
    (void)params;
    (void)cbContext;
    if (reset)
        printf("sdrplay_api_StreamBCallback: numSamples=%u\n", numSamples);

    // Process stream callback data here - this callback will only be used in dual tuner mode

    return;
}

void EventCallback(sdrplay_api_EventT eventId, sdrplay_api_TunerSelectT tuner, sdrplay_api_EventParamsT *params, void *cbContext)
{
    (void)cbContext;
    switch(eventId)
    {
    case sdrplay_api_GainChange:
        printf("sdrplay_api_EventCb: %s, tuner=%s gRdB=%d lnaGRdB=%d systemGain=%.2f\n",
               "sdrplay_api_GainChange", (tuner == sdrplay_api_Tuner_A)? "sdrplay_api_Tuner_A":
               "sdrplay_api_Tuner_B", params->gainParams.gRdB, params->gainParams.lnaGRdB,
               params->gainParams.currGain);
        break;

    case sdrplay_api_PowerOverloadChange:
        printf("sdrplay_api_PowerOverloadChange: tuner=%s powerOverloadChangeType=%s\n",
               (tuner == sdrplay_api_Tuner_A)? "sdrplay_api_Tuner_A": "sdrplay_api_Tuner_B",
               (params->powerOverloadParams.powerOverloadChangeType ==
               sdrplay_api_Overload_Detected)? "sdrplay_api_Overload_Detected":
               "sdrplay_api_Overload_Corrected");
        // Send update message to acknowledge power overload message received
        sdrplay_api_Update(chosenDevice->dev, tuner, sdrplay_api_Update_Ctrl_OverloadMsgAck,sdrplay_api_Update_Ext1_None);

        break;

    case sdrplay_api_RspDuoModeChange:
        printf("sdrplay_api_EventCb: %s, tuner=%s modeChangeType=%s\n",
               "sdrplay_api_RspDuoModeChange", (tuner == sdrplay_api_Tuner_A)?
               "sdrplay_api_Tuner_A": "sdrplay_api_Tuner_B",
               (params->rspDuoModeParams.modeChangeType == sdrplay_api_MasterInitialised)?
               "sdrplay_api_MasterInitialised":
               (params->rspDuoModeParams.modeChangeType == sdrplay_api_SlaveAttached)?
               "sdrplay_api_SlaveAttached":
               (params->rspDuoModeParams.modeChangeType == sdrplay_api_SlaveDetached)?
               "sdrplay_api_SlaveDetached":
               (params->rspDuoModeParams.modeChangeType == sdrplay_api_SlaveInitialised)?
               "sdrplay_api_SlaveInitialised":
               (params->rspDuoModeParams.modeChangeType == sdrplay_api_SlaveUninitialised)?
               "sdrplay_api_SlaveUninitialised":
               (params->rspDuoModeParams.modeChangeType == sdrplay_api_MasterDllDisappeared)?
               "sdrplay_api_MasterDllDisappeared":
               (params->rspDuoModeParams.modeChangeType == sdrplay_api_SlaveDllDisappeared)?
               "sdrplay_api_SlaveDllDisappeared": "unknown type");

        if (params->rspDuoModeParams.modeChangeType == sdrplay_api_MasterInitialised)
        {
            masterInitialised = 1;
        }
        if (params->rspDuoModeParams.modeChangeType == sdrplay_api_SlaveUninitialised)
        {
            slaveUninitialised = 1;
        }
        break;

    case sdrplay_api_DeviceRemoved:
        printf("sdrplay_api_EventCb: %s\n", "sdrplay_api_DeviceRemoved");
        iq_pipeline_stop();
        break;

    default:
        printf("sdrplay_api_EventCb: %d, unknown event\n", eventId);
        break;
    }
}


int capture_sdrplay(const CaptureOptions *options)
{
    sdrplay_api_DeviceT devs[6];
    unsigned int ndev = 0;
    int i;
    float ver = 0.0;
    sdrplay_api_ErrT err;
    sdrplay_api_DeviceParamsT *deviceParams = NULL;
    sdrplay_api_CallbackFnsT cbFns;
    sdrplay_api_RxChannelParamsT *chParams;
    int debug_mode = options->debug_mode;
    unsigned char biasTflag = options->bias_t;
    char selectedAntennaPort = options->antenna_port;

    int reqTuner = 0;
    int master_slave = 0;
    int device_selected = 0;
    int device_initialized = 0;
    int capture_started = 0;

    unsigned int chosenIdx = 0;
    
    printf("requested Tuner%c Mode=%s\n", (reqTuner == 0)? 'A': 'B', (master_slave == 0)?
               "Single_Tuner": "Master/Slave");

    if (options->cancel_requested != NULL &&
        atomic_load(options->cancel_requested)) {
        return 0;
    }
    if (load_sdrplay_api() != 0) {
        return 0;
    }

    // Open API//////////
    if ((err = sdrplay_api_Open()) != sdrplay_api_Success)
    {
        printf("sdrplay_api_Open failed %s\n", sdrplay_api_GetErrorString(err));
        unload_sdrplay_api();
        return 0;
    }
    else
    {
        // Enable debug logging output////////
        //if ((err = sdrplay_api_DebugEnable(NULL, 1)) != sdrplay_api_Success)
        //{
        //    printf("sdrplay_api_DebugEnable failed %s\n", sdrplay_api_GetErrorString(err));
        //}

        // Check API versions match /////////////
        if ((err = sdrplay_api_ApiVersion(&ver)) != sdrplay_api_Success)
        {
            printf("sdrplay_api_ApiVersion failed %s\n", sdrplay_api_GetErrorString(err));
        }
	else
	{
            printf("sdrplay_api_ApiVersion: %f\n", SDRPLAY_API_VERSION);
	}
        if (ver != SDRPLAY_API_VERSION)
        {
            printf("API version don't match (local=%.2f dll=%.2f)\n", SDRPLAY_API_VERSION, ver);
            goto CloseApi;
        }

        // Lock API while device selection is performed /////////////
        sdrplay_api_LockDeviceApi();

        // Fetch list of available devices
        if ((err = sdrplay_api_GetDevices(devs, &ndev, sizeof(devs) /
               sizeof(sdrplay_api_DeviceT))) != sdrplay_api_Success)
        {
            printf("sdrplay_api_GetDevices failed %s\n", sdrplay_api_GetErrorString(err));
            goto UnlockDeviceAndCloseApi;
        }
        printf("MaxDevs=%zu NumDevs=%u\n", sizeof(devs) / sizeof(sdrplay_api_DeviceT), ndev);
        if (ndev == 0)
        {
            printf("No SDRplay devices found\n");
            goto UnlockDeviceAndCloseApi;
        }
        if (ndev > 0)
        {
            for (i = 0; i < (int)ndev; i++)
            {
                if (devs[i].hwVer == SDRPLAY_RSPduo_ID)
                    printf("Dev%d: SerNo=%s hwVer=%d tuner=0x%.2x rspDuoMode=0x%.2x\n", i,
                       devs[i].SerNo, devs[i].hwVer , devs[i].tuner, devs[i].rspDuoMode);
                else
                    printf("Dev%d: SerNo=%s hwVer=%d tuner=0x%.2x\n", i, devs[i].SerNo,
                       devs[i].hwVer, devs[i].tuner);
            }

            // Choose device
            {
                // Select the configured unit, or retain legacy first-device behavior.
                for (i = 0; i < (int)ndev; i++)
                {
                    int supported =
                        devs[i].hwVer == SDRPLAY_RSPdx_ID ||
                        devs[i].hwVer == SDRPLAY_RSP1A_ID ||
                        devs[i].hwVer == SDRPLAY_RSPdxR2_ID ||
                        devs[i].hwVer == SDRPLAY_RSP1B_ID ||
                        devs[i].hwVer == SDRPLAY_RSP2_ID;
                    int matches_selection =
                        options->device_brand[0] == '\0' ||
                        (strcmp(sdrplay_device_type(devs[i].hwVer,
                                                    (char[32]){0}, 32),
                                options->device_type) == 0 &&
                         (options->device_serial[0] == '\0' ||
                          strcmp(devs[i].SerNo, options->device_serial) == 0));
                    if (supported && matches_selection)
                    {
                    chosenIdx = i;
                    break;
                    }
                }
            }
            if (i == (int)ndev)
            {
                if (options->device_brand[0] != '\0') {
                    fprintf(stderr, "Selected SDRplay device %s (%s) is not available or supported\n",
                            options->device_type, options->device_serial);
                } else {
                    printf("Couldn't find a suitable device to open - exiting\n");
                }
                goto UnlockDeviceAndCloseApi;
            }
            printf("chosenDevice = %d\n", chosenIdx);
            chosenDevice = &devs[chosenIdx];

            // Select chosen device //////////
            if ((err = sdrplay_api_SelectDevice(chosenDevice)) != sdrplay_api_Success)
            {
                printf("sdrplay_api_SelectDevice failed %s\n", sdrplay_api_GetErrorString(err));
                goto UnlockDeviceAndCloseApi;
            }
            device_selected = 1;

            // Unlock API now that device is selected
            sdrplay_api_UnlockDeviceApi();

            // Get Device paramters ///////////////// 
            if ((err = sdrplay_api_GetDeviceParams(chosenDevice->dev, &deviceParams)) !=
               sdrplay_api_Success)
            {
                printf("sdrplay_api_GetDeviceParams failed %s\n",
                      sdrplay_api_GetErrorString(err));
                goto CloseApi;
            }
		else
		{
                printf("sdrplay_api_GetDeviceParams retrieved\n");
		}

            // Check for NULL pointers before changing settings
            if (deviceParams == NULL)
            {
                printf("sdrplay_api_GetDeviceParams returned NULL deviceParams pointer\n");
                goto CloseApi;
            }

            // Configure dev parameters  /////////////////////
            if (deviceParams->devParams != NULL)
            {
              // This will be NULL for slave devices, only the master can change these parameters
                // Only need to update non-default settings
                if (master_slave == 0)
                {
 		    deviceParams->devParams->mode = sdrplay_api_ISOCH; 
 		    //deviceParams->devParams->mode = sdrplay_api_BULK; 
                    deviceParams->devParams->fsFreq.fsHz = H_SAMPLE_RATE ;
                    if (options->device_brand[0] != '\0' &&
                        !(selectedAntennaPort == 'B' &&
                          ((chosenDevice->hwVer == SDRPLAY_RSPdx_ID) ||
                           (chosenDevice->hwVer == SDRPLAY_RSPdxR2_ID) ||
                           (chosenDevice->hwVer == SDRPLAY_RSP2_ID)))) {
                        biasTflag = 0;
                    }
	            if ((chosenDevice->hwVer == SDRPLAY_RSPdx_ID) || (chosenDevice->hwVer == SDRPLAY_RSPdxR2_ID))
		    {
			    switch (selectedAntennaPort) {
				  case 'A':
					deviceParams->devParams->rspDxParams.antennaSel = sdrplay_api_RspDx_ANTENNA_A;
				    break;
				  case 'B':
					deviceParams->devParams->rspDxParams.antennaSel = sdrplay_api_RspDx_ANTENNA_B;
				    break;
				  case 'C':
					deviceParams->devParams->rspDxParams.antennaSel = sdrplay_api_RspDx_ANTENNA_C;
				    break;
				  default:
					deviceParams->devParams->rspDxParams.antennaSel = sdrplay_api_RspDx_ANTENNA_A;
		 	    }
			    deviceParams->devParams->rspDxParams.rfNotchEnable=0;
			    deviceParams->devParams->rspDxParams.rfDabNotchEnable=1;
			    deviceParams->devParams->rspDxParams.biasTEnable = biasTflag;
                            fprintf(stderr, "SDRplay antenna port selected: %c\n",
                                    selectedAntennaPort);
                            fprintf(stderr, "SDRplay bias-T %s\n",
                                    biasTflag ? "enabled" : "disabled");
		    }
	            if ((chosenDevice->hwVer == SDRPLAY_RSP1A_ID) || (chosenDevice->hwVer == SDRPLAY_RSP1B_ID))
		    {
			    deviceParams->devParams->rsp1aParams.rfNotchEnable=0;
			    deviceParams->devParams->rsp1aParams.rfDabNotchEnable=1;
			    deviceParams->rxChannelA->rsp1aTunerParams.biasTEnable=biasTflag;
                            fprintf(stderr, "SDRplay bias-T %s\n",
                                    biasTflag ? "enabled" : "disabled");
		    }
	            if (chosenDevice->hwVer == SDRPLAY_RSP2_ID )
		    {
                            char rsp2_antenna_port =
                                options->device_brand[0] != '\0'
                                ? selectedAntennaPort
                                : 'B';
                            unsigned char rsp2_bias_t =
                                options->device_brand[0] != '\0'
                                ? biasTflag && selectedAntennaPort == 'B'
                                : 0;
                            switch (rsp2_antenna_port) {
                            case 'A':
                                deviceParams->rxChannelA->rsp2TunerParams.antennaSel =
                                    sdrplay_api_Rsp2_ANTENNA_A;
                                deviceParams->rxChannelA->rsp2TunerParams.amPortSel =
                                    sdrplay_api_Rsp2_AMPORT_2;
                                break;
                            case 'B':
                                deviceParams->rxChannelA->rsp2TunerParams.antennaSel =
                                    sdrplay_api_Rsp2_ANTENNA_B;
                                deviceParams->rxChannelA->rsp2TunerParams.amPortSel =
                                    sdrplay_api_Rsp2_AMPORT_2;
                                break;
                            case 'C':
                                deviceParams->rxChannelA->rsp2TunerParams.amPortSel =
                                    sdrplay_api_Rsp2_AMPORT_1;
                                break;
                            default:
                                fprintf(stderr, "invalid RSP2 antenna port: %c\n",
                                        rsp2_antenna_port);
                                goto CloseApi;
                            }
			    deviceParams->rxChannelA->rsp2TunerParams.rfNotchEnable=0;
			    deviceParams->rxChannelA->rsp2TunerParams.biasTEnable = rsp2_bias_t;
                            fprintf(stderr, "SDRplay antenna port selected: %c\n",
                                    rsp2_antenna_port);
                            fprintf(stderr, "SDRplay bias-T %s\n",
                                    rsp2_bias_t ? "enabled" : "disabled");
		    }




            // Configure tuner parameters (depends on selected Tuner which set of parameters to use)
            chParams = deviceParams->rxChannelA;
            if (chParams != NULL)
            {


                chParams->tunerParams.loMode = sdrplay_api_LO_Auto;
                chParams->tunerParams.rfFreq.rfHz = (float)FREQ_TUNER; //(1/4 times sampling freq after decimation)
                chParams->tunerParams.bwType = sdrplay_api_BW_0_200;
                chParams->tunerParams.ifType = sdrplay_api_IF_Zero;
                //chParams->tunerParams.ifType = sdrplay_api_IF_0_450;
                chParams->tunerParams.gain.gRdB = 30;
                //chParams->tunerParams.gain.LNAstate = 3; // LNAstate3 = 9dB (gain reduction)
                //chParams->tunerParams.gain.LNAstate = 4; // LNAstate4 = 12dB (gain reduction)
		//chParams->tunerParams.gain.LNAstate = 5; // LNAstate5 = 15dB (gain reduction)
                //chParams->tunerParams.gain.LNAstate = 8; // LNAstate4 = 30dB (gain reduction)
                chParams->tunerParams.gain.LNAstate = 0; // LNAstate0 = 0dB  FOR USE WITH FURUNO NAVTEX ANTENNA
        	chParams->ctrlParams.decimation.enable=1;
		chParams->ctrlParams.decimation.decimationFactor=  H_DECIMATION_FACTOR;
                // set AGC
                //chParams->ctrlParams.agc.enable = sdrplay_api_AGC_DISABLE;
                chParams->ctrlParams.agc.enable = sdrplay_api_AGC_5HZ;
            }
            else
            {
                printf("sdrplay_api_GetDeviceParams returned NULL chParams pointer\n");
                goto CloseApi;
            }
        	printf("devParams->fsFreq.fsHz: %f \n", deviceParams->devParams->fsFreq.fsHz);
        	printf("rxChannelA->tunerParams.rfFreq.rfHz: %f \n", deviceParams->rxChannelA->tunerParams.rfFreq.rfHz);

                }
                else
                {
                    // Can't change Fs in master/slave mode
                printf("unexpected slave device config\n");
                goto CloseApi;
                }
            }


            // Assign callback functions to be passed to sdrplay_api_Init()
            cbFns.StreamACbFn = StreamACallback;
            cbFns.StreamBCbFn = StreamBCallback;
            cbFns.EventCbFn = EventCallback;

            if (options->cancel_requested != NULL &&
                atomic_load(options->cancel_requested)) {
                goto CloseApi;
            }

            if (iq_pipeline_init((int)IN_SAMPLE_RATE) != 0)
            {
                goto CloseApi;
            }
            if (options->cancel_requested != NULL &&
                atomic_load(options->cancel_requested)) {
                goto CloseApi;
            }

	    //////////////////// LET'S START ///////////////////////////////////
            // Now we're ready to start by calling the initialisation function
            // This will configure the device and start streaming

            if ((err = sdrplay_api_Init(chosenDevice->dev, &cbFns, NULL)) != sdrplay_api_Success)
            {
                printf("sdrplay_api_Init failed %s\n", sdrplay_api_GetErrorString(err));
                if (err == sdrplay_api_StartPending) // This can happen if we're starting in master/slave mode as a slave and the master is not yet running
                {
                    while(1)
                    {
                        if (options->cancel_requested != NULL &&
                            atomic_load(options->cancel_requested)) {
                            goto CloseApi;
                        }
                        sleep(1);
                        if (masterInitialised) // Keep polling flag set in event callback until the master is initialised
                        {
                            // Redo call - should succeed this time
                            if ((err = sdrplay_api_Init(chosenDevice->dev, &cbFns, NULL)) != sdrplay_api_Success)
                            {
                                printf("sdrplay_api_Init failed %s\n", sdrplay_api_GetErrorString(err));
                            }
                        printf("Waiting for master to initialise\n");
                            goto CloseApi;
                        }
                    }
                }
                else
		{

		}
                    goto CloseApi;
            }
            device_initialized = 1;
            capture_started = 1;

            if (options->cancel_requested != NULL &&
                atomic_load(options->cancel_requested)) {
                goto CloseApi;
            }
            iq_pipeline_run(debug_mode);
            goto CloseApi;
        }
UnlockDeviceAndCloseApi:
        // Unlock API
        sdrplay_api_UnlockDeviceApi();

CloseApi:
        if (device_initialized)
        {
            if ((err = sdrplay_api_Uninit(chosenDevice->dev)) != sdrplay_api_Success)
            {
                printf("sdrplay_api_Uninit failed %s\n", sdrplay_api_GetErrorString(err));
            }
        }
        if (device_selected)
        {
            if ((err = sdrplay_api_ReleaseDevice(chosenDevice)) != sdrplay_api_Success)
            {
                printf("sdrplay_api_ReleaseDevice failed %s\n", sdrplay_api_GetErrorString(err));
            }
        }
        iq_pipeline_destroy();
        // Close API
        sdrplay_api_Close();
        chosenDevice = NULL;
    }
    unload_sdrplay_api();
    return capture_started;
}
