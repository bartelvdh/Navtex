#define _XOPEN_SOURCE    
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <cjson/cJSON.h>
#include <sqlite3.h>
#include <time.h>
#include "message_store.h"

extern char* strdup(const char*);

#define TS_SIZE 20

#define MESSAGE_PURGE_AGE 60*60*72  			//72 hours in seconds
#define MESSAGE_WEAHTER_FCST_AGE_LIMIT 60*60*28  	//28 hours in seconds mark weather fcsts as old when reaching this age



time_t my_timegm(struct tm *tm) {
    time_t t = mktime(tm);       // mktime assumes the input is in local time
    return t - timezone;         // Adjust for timezone offset to get UTC time
} 

void get_current_timestamp(char *cts)
{
   struct tm timeinfo;
   time_t timestamp;

   timestamp = time(NULL);
   gmtime_r(&timestamp, &timeinfo); 
   strftime(cts, TS_SIZE, "%Y-%m-%d %H:%M:%S", &timeinfo);
}


// Function to calculate the difference in seconds between timestamp and current time
long calculate_time_difference(char *timestamp) {
    struct tm tm;
    time_t given_time, current_time;

    // Parse the input timestamp string into struct tm
    memset(&tm, 0, sizeof(struct tm)); // Initialize the structure to zero
    if (strptime(timestamp, "%Y-%m-%d %H:%M:%S", &tm) == NULL) {
        memset(&tm, 0, sizeof(struct tm));
        strptime(timestamp, "%Y-%m-%d %H:%M", &tm);
    }

    // Convert struct tm to time_t (seconds since epoch)
    given_time = my_timegm(&tm);

    // Get the current time in UTC
    current_time = time(NULL);

    // Calculate and return the difference in seconds
    return difftime(current_time, given_time);
}


static int get_schema_version(sqlite3 *db, int *version) {
        sqlite3_stmt *stmt = NULL;
        int rc = sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &stmt, NULL);
        if (rc != SQLITE_OK) {
                return rc;
        }

        rc = sqlite3_step(stmt);
        if (rc == SQLITE_ROW) {
                *version = sqlite3_column_int(stmt, 0);
                rc = SQLITE_OK;
        }

        int finalize_rc = sqlite3_finalize(stmt);
        if (rc == SQLITE_OK && finalize_rc != SQLITE_OK) {
                rc = finalize_rc;
        }
        return rc;
}

static int ensure_message_schema(sqlite3 *db) {
        int version = 0;
        int rc = get_schema_version(db, &version);
        if (rc != SQLITE_OK || version >= 2) {
                if (rc != SQLITE_OK) {
                        fprintf(stderr, "Failed to read SQLite schema version: %s\n", sqlite3_errmsg(db));
                }
                return rc;
        }

        char *error = NULL;
        rc = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, &error);
        if (rc != SQLITE_OK) {
                fprintf(stderr, "Failed to begin SQLite schema migration: %s\n",
                        error != NULL ? error : sqlite3_errmsg(db));
                sqlite3_free(error);
                return rc;
        }
        sqlite3_free(error);
        error = NULL;

        rc = get_schema_version(db, &version);
        if (rc == SQLITE_OK && version < 1) {
                rc = sqlite3_exec(
                        db,
                        "ALTER TABLE messages ADD COLUMN char_count INTEGER;"
                        "ALTER TABLE messages ADD COLUMN error_count INTEGER;"
                        "ALTER TABLE messages ADD COLUMN is_complete INTEGER;"
                        "PRAGMA user_version = 1;",
                        NULL,
                        NULL,
                        &error);
        }
        if (rc == SQLITE_OK && version < 2) {
                rc = sqlite3_exec(
                        db,
                        "CREATE TABLE IF NOT EXISTS devices ("
                        "id INTEGER PRIMARY KEY AUTOINCREMENT,"
                        "brand TEXT NOT NULL,"
                        "type TEXT NOT NULL,"
                        "serial TEXT NOT NULL);"
                        "CREATE UNIQUE INDEX IF NOT EXISTS config_tag_unique "
                        "ON config(tag);"
                        "INSERT OR IGNORE INTO config (tag, value) VALUES "
                        "('Rx1brand', ''),"
                        "('Rx1type', ''),"
                        "('Rx1sn', ''),"
                        "('Rx1port', ''),"
                        "('Rx1biasT', '0'),"
                        "('Rx1gain', '10');"
                        "PRAGMA user_version = 2;",
                        NULL,
                        NULL,
                        &error);
        }
        if (rc == SQLITE_OK) {
                rc = sqlite3_exec(db, "COMMIT", NULL, NULL, &error);
        }
        if (rc != SQLITE_OK) {
                fprintf(stderr, "Failed to migrate SQLite message schema: %s\n",
                        error != NULL ? error : sqlite3_errmsg(db));
                sqlite3_free(error);
                sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
                return rc;
        }

        sqlite3_free(error);
        return SQLITE_OK;
}

void open_db(sqlite3 **db) {
        *db = NULL;
        int rc = sqlite3_open(DATA_FILE, db);
        if (rc != SQLITE_OK) {
                fprintf(stderr, "Failed to open SQLite database: %s\n",
                        *db != NULL ? sqlite3_errmsg(*db) : sqlite3_errstr(rc));
                if (*db != NULL) {
                        sqlite3_close(*db);
                        *db = NULL;
                }
                return;
        }
        sqlite3_busy_timeout(*db, 5000);

        if (ensure_message_schema(*db) != SQLITE_OK) {
                sqlite3_close(*db);
                *db = NULL;
        }
}


int add_message(char *bbbb, char *message, int freq, int error_count, int is_complete) {
        char timestamp_str[TS_SIZE];
        int char_count = 0;
        for (const unsigned char *character = (const unsigned char *)message;
             *character != '\0';
             character++) {
                if (*character != '\n' && *character != '\r') {
                        char_count++;
                }
        }

        sqlite3 *db;
        sqlite3_stmt *stmt;


        get_current_timestamp(timestamp_str);
         
	open_db(&db);
        if (db == NULL)
        {
                printf("Failed to open DB\n");
                return -1;
        }
	sqlite3_prepare_v2(db, "delete from messages where bbbb = ?1 ", -1, &stmt, NULL);
        sqlite3_bind_text(stmt, 1, bbbb, -1, SQLITE_STATIC);
	sqlite3_step(stmt); 
        sqlite3_finalize(stmt);

	sqlite3_prepare_v2(db, "insert into messages (bbbb,message,timestamp,age,freq,char_count,error_count,is_complete) values ( ?1 , ?2 , ?3 ,'NEW',?4,?5,?6,?7)", -1, &stmt, NULL);
        sqlite3_bind_text(stmt, 1, bbbb,          -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 2, message,       -1, SQLITE_STATIC);
        sqlite3_bind_text(stmt, 3, timestamp_str, -1, SQLITE_STATIC);
        sqlite3_bind_int(stmt, 4, freq);
        sqlite3_bind_int(stmt, 5, char_count);
        sqlite3_bind_int(stmt, 6, error_count);
        sqlite3_bind_int(stmt, 7, is_complete);
 
	if (sqlite3_step(stmt) == SQLITE_DONE) 
	{ 
 	       sqlite3_finalize(stmt);
		sqlite3_close(db);
		return 0; 
	}
	else
	{ 
       		sqlite3_finalize(stmt);
		sqlite3_close(db);
		return -2; 
	}
}



char *get_message_list() {
// create a cJSON object
cJSON *json = cJSON_CreateArray();

	long td;
        sqlite3 *db;
        sqlite3_stmt *stmt;


        purge_old_messages();
        open_db(&db);
        if (db == NULL)
        {
                printf("Failed to open DB\n");
                return ((char *) 0);
        }

        //sqlite3_prepare_v2(db, "select id,bbbb,timestamp,age,freq from messages order by timestamp desc", -1, &stmt, NULL);
        sqlite3_prepare_v2(db, "select messages.id as id,bbbb,timestamp,age,freq,char_count,error_count,is_complete from messages, config AS CO1, config AS CO2 where (freq=518 and CO1.tag='stations518' and instr(CO1.value,substr(bbbb,1,1))>0 and CO2.tag='messages518' and instr(CO2.value,substr(bbbb,2,1)) > 0) OR  (freq=490 and CO1.tag='stations490' and instr(CO1.value,substr(bbbb,1,1))>0 and CO2.tag='messages490' and instr(CO2.value,substr(bbbb,2,1)) > 0) order by timestamp desc", -1, &stmt, NULL);



        while (sqlite3_step(stmt) == SQLITE_ROW) {
                int i;
                int num_cols = sqlite3_column_count(stmt);

		cJSON *element = cJSON_CreateObject();
                for (i = 0; i < num_cols; i++)
                {
                        if(strcmp(sqlite3_column_name(stmt,i),"timestamp") == 0)
                        {
				//printf("time diff: %ld\n",calculate_time_difference((char*)sqlite3_column_text(stmt, i) ) ) ;
			}
                        switch (sqlite3_column_type(stmt, i))
                        {
                        case (SQLITE3_TEXT):
				if(strcmp(sqlite3_column_name(stmt,i),"age")==0) {
        				td = calculate_time_difference((char*)sqlite3_column_text(stmt, 2) );
					if (td > MESSAGE_WEAHTER_FCST_AGE_LIMIT && sqlite3_column_text(stmt, 1)[1] == 'E' ) {
						cJSON_AddStringToObject(element, sqlite3_column_name(stmt,i), "old" );
					}
					else { 
						cJSON_AddStringToObject(element, sqlite3_column_name(stmt,i), (const char *) sqlite3_column_text(stmt, i));
					}
				}
				else {
					cJSON_AddStringToObject(element, sqlite3_column_name(stmt,i), (const char *) sqlite3_column_text(stmt, i));
				}
				if(strcmp(sqlite3_column_name(stmt,i),"bbbb")==0) {
					switch( sqlite3_column_text(stmt, i)[1]) {
				  	case 'A': 	
						cJSON_AddStringToObject(element, "type","NAV Warning" );
						break;	
				  	case 'B': 	
						cJSON_AddStringToObject(element, "type","MET Warning" );
						break;	
				  	case 'C': 	
						cJSON_AddStringToObject(element, "type","ICE report" );
						break;	
				  	case 'D': 	
						cJSON_AddStringToObject(element, "type","Search and Rescue" );
						break;	
				  	case 'E': 	
						cJSON_AddStringToObject(element, "type","MET Forecast" );
						break;	
				  	case 'F': 	
						cJSON_AddStringToObject(element, "type","Pilot message" );
						break;	
				  	case 'G': 	
						cJSON_AddStringToObject(element, "type","AIS message" );
						break;	
				  	case 'H': 	
						cJSON_AddStringToObject(element, "type","Loran C message" );
						break;	
				  	case 'J': 	
						cJSON_AddStringToObject(element, "type","SatNav message" );
						break;	
				  	case 'L': 	
						cJSON_AddStringToObject(element, "type","NAV Warning" );
						break;	
				  	case 'V': 	
						cJSON_AddStringToObject(element, "type","Ntc to Fisherman" );
						break;	
					default:
						cJSON_AddStringToObject(element, "type","Unknown" );
						break;	

					}
				}

                                //printf("sqlite_CT: %s, ", sqlite3_column_text(stmt, i));
                                break;
                        case (SQLITE_INTEGER):
 				cJSON_AddNumberToObject(element, sqlite3_column_name(stmt,i), sqlite3_column_int(stmt, i));
                 //               printf("%d, ", sqlite3_column_int(stmt, i));
                                break;
                        case (SQLITE_FLOAT):
                                break;
                        case (SQLITE_NULL):
                                cJSON_AddNullToObject(element, sqlite3_column_name(stmt, i));
                                break;
                        default:
                                break;
                        }
                }
		cJSON_AddItemToArray(json,element);
        }

        sqlite3_finalize(stmt);

sqlite3_close(db);


char *json_str = cJSON_Print(json);
char *result = strdup(json_str); 
cJSON_Delete(json);
return result;
}




void purge_old_messages() {

        sqlite3 *db;
        sqlite3_stmt *stmt;
	int purge_list[100];
	int pl_index;
	long td;
	int i;
	int rc;

	open_db(&db);
        if (db == NULL)
        {
                printf("Failed to open DB\n");
		return;
        }
        pl_index=0;
        rc = sqlite3_prepare_v2(db, "select id,bbbb,timestamp from messages order by timestamp asc", -1, &stmt, NULL);
	if (rc != SQLITE_OK) {
       		fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        	sqlite3_close(db);
        	return;
    	}

        while ((sqlite3_step(stmt) == SQLITE_ROW) && (pl_index<(99))) {
        	td = calculate_time_difference((char*)sqlite3_column_text(stmt, 2) );
		if (td > MESSAGE_PURGE_AGE) {
			purge_list[pl_index]=sqlite3_column_int(stmt, 0);
			pl_index++;
		}
        }
        sqlite3_finalize(stmt);
	i=0;
	while ( i < pl_index) {
        	sqlite3_prepare_v2(db, "delete from messages where id = ?1 ", -1, &stmt, NULL);
		sqlite3_bind_int(stmt, 1,purge_list[i]);
		sqlite3_step(stmt); 
		sqlite3_finalize(stmt);
		i++;
        }
	sqlite3_close(db);


return;
}


char *get_message_text(unsigned int m_id) {
// create a cJSON object
cJSON *json = cJSON_CreateObject();


        char sql_str[80];
        sqlite3 *db;

        sqlite3_stmt *stmt;
        open_db(&db);

        if (db == NULL)
        {
                printf("Failed to open DB\n");
                return ((char *) 0);
        }
	sprintf(sql_str,"select message from messages where id=%u",m_id);
        sqlite3_prepare_v2(db, sql_str, -1, &stmt, NULL);

        if (sqlite3_step(stmt) == SQLITE_ROW) {
		cJSON_AddStringToObject(json, sqlite3_column_name(stmt,0), (const char *) sqlite3_column_text(stmt, 0));
        }

        sqlite3_finalize(stmt);


	sprintf(sql_str,"update messages set age='' where id=%u",m_id);
        sqlite3_prepare_v2(db, sql_str, -1, &stmt, NULL);
        sqlite3_step(stmt);

        sqlite3_finalize(stmt);


sqlite3_close(db);




char *json_str = cJSON_Print(json);
char *result = strdup(json_str); 
cJSON_Delete(json);
return result;
}


void free_json_str(char *json_str)
{
	cJSON_free(json_str);
}


char *get_config() {
// create a cJSON object
cJSON *json = cJSON_CreateArray();


        sqlite3 *db;
        sqlite3_stmt *stmt;
        open_db(&db);

        if (db == NULL)
        {
                printf("Failed to open DB\n");
                return ((char *) 0);
        }

        sqlite3_prepare_v2(db, "select * from config", -1, &stmt, NULL);

        while (sqlite3_step(stmt) == SQLITE_ROW) {
                int i;
                int num_cols = sqlite3_column_count(stmt);

		cJSON *element = cJSON_CreateObject();
                for (i = 0; i < num_cols; i++)
                {
                        switch (sqlite3_column_type(stmt, i))
                        {
                        case (SQLITE3_TEXT):
				cJSON_AddStringToObject(element, sqlite3_column_name(stmt,i), (const char *) sqlite3_column_text(stmt, i));
                                break;
                        case (SQLITE_INTEGER):
 				cJSON_AddNumberToObject(element, sqlite3_column_name(stmt,i), sqlite3_column_int(stmt, i));
                                break;
                        case (SQLITE_FLOAT):
                                break;
                        default:
                                break;
                        }
                }
		cJSON_AddItemToArray(json,element);
        }

        sqlite3_finalize(stmt);

sqlite3_close(db);


char *json_str = cJSON_Print(json);
char *result = strdup(json_str); // Allocate a new copy
cJSON_Delete(json);
return result;
}


char *update_config(char* tag,char* value) {
        sqlite3 *db;
        sqlite3_stmt *stmt = NULL;
        open_db(&db);

        if (db == NULL)
        {
                fprintf(stderr, "Failed to open DB while updating configuration\n");
                return NULL;
        }
        int rc = sqlite3_prepare_v2(db,
                "INSERT INTO config (tag, value) VALUES (?1, ?2) "
                "ON CONFLICT(tag) DO UPDATE SET value = excluded.value",
                -1, &stmt, NULL);
        if (rc == SQLITE_OK) {
                sqlite3_bind_text(stmt, 1, tag, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(stmt, 2, value, -1, SQLITE_TRANSIENT);
                rc = sqlite3_step(stmt);
                if (rc == SQLITE_DONE) {
                        rc = SQLITE_OK;
                }
        }
        sqlite3_finalize(stmt);
        if (rc != SQLITE_OK) {
                fprintf(stderr, "Failed to update configuration: %s\n", sqlite3_errmsg(db));
        }
        sqlite3_close(db);
        return rc == SQLITE_OK ? strdup("{}") : NULL;
}

char *get_devices() {
        cJSON *json = cJSON_CreateArray();
        sqlite3 *db;
        sqlite3_stmt *stmt = NULL;

        if (json == NULL) {
                return NULL;
        }
        open_db(&db);
        if (db == NULL) {
                cJSON_Delete(json);
                return NULL;
        }

        int rc = sqlite3_prepare_v2(db,
                "SELECT brand, type, serial FROM devices ORDER BY brand, type, serial",
                -1, &stmt, NULL);
        if (rc != SQLITE_OK) {
                fprintf(stderr, "Failed to read receiver devices: %s\n", sqlite3_errmsg(db));
                sqlite3_close(db);
                cJSON_Delete(json);
                return NULL;
        }
        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
                cJSON *device = cJSON_CreateObject();
                if (device == NULL ||
                    cJSON_AddStringToObject(device, "brand",
                            (const char *)sqlite3_column_text(stmt, 0)) == NULL ||
                    cJSON_AddStringToObject(device, "type",
                            (const char *)sqlite3_column_text(stmt, 1)) == NULL ||
                    cJSON_AddStringToObject(device, "serial",
                            (const char *)sqlite3_column_text(stmt, 2)) == NULL) {
                        cJSON_Delete(device);
                        sqlite3_finalize(stmt);
                        sqlite3_close(db);
                        cJSON_Delete(json);
                        return NULL;
                }
                cJSON_AddItemToArray(json, device);
        }
        sqlite3_finalize(stmt);
        sqlite3_close(db);
        if (rc != SQLITE_DONE) {
                cJSON_Delete(json);
                return NULL;
        }

        char *json_str = cJSON_Print(json);
        char *result = json_str != NULL ? strdup(json_str) : NULL;
        cJSON_free(json_str);
        cJSON_Delete(json);
        return result;
}

int replace_devices_for_brand(const char *brand, const ReceiverDevice *devices,
                              size_t device_count) {
        sqlite3 *db;
        sqlite3_stmt *delete_stmt = NULL;
        sqlite3_stmt *insert_stmt = NULL;
        int rc;

        open_db(&db);
        if (db == NULL) {
                return -1;
        }

        rc = sqlite3_exec(db, "BEGIN IMMEDIATE", NULL, NULL, NULL);
        if (rc == SQLITE_OK) {
                rc = sqlite3_prepare_v2(db, "DELETE FROM devices WHERE brand = ?1",
                                        -1, &delete_stmt, NULL);
        }
        if (rc == SQLITE_OK) {
                sqlite3_bind_text(delete_stmt, 1, brand, -1, SQLITE_TRANSIENT);
                rc = sqlite3_step(delete_stmt);
                if (rc == SQLITE_DONE) {
                        rc = SQLITE_OK;
                }
        }
        sqlite3_finalize(delete_stmt);

        if (rc == SQLITE_OK) {
                rc = sqlite3_prepare_v2(db,
                        "INSERT INTO devices (brand, type, serial) VALUES (?1, ?2, ?3)",
                        -1, &insert_stmt, NULL);
        }
        for (size_t i = 0; rc == SQLITE_OK && i < device_count; i++) {
                sqlite3_bind_text(insert_stmt, 1, devices[i].brand, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(insert_stmt, 2, devices[i].type, -1, SQLITE_TRANSIENT);
                sqlite3_bind_text(insert_stmt, 3, devices[i].serial, -1, SQLITE_TRANSIENT);
                rc = sqlite3_step(insert_stmt);
                if (rc == SQLITE_DONE) {
                        rc = sqlite3_reset(insert_stmt);
                }
        }
        sqlite3_finalize(insert_stmt);

        if (rc == SQLITE_OK) {
                rc = sqlite3_exec(db, "COMMIT", NULL, NULL, NULL);
        }
        if (rc != SQLITE_OK) {
                fprintf(stderr, "Failed to refresh %s device inventory: %s\n",
                        brand, sqlite3_errmsg(db));
                sqlite3_exec(db, "ROLLBACK", NULL, NULL, NULL);
        }
        sqlite3_close(db);
        return rc == SQLITE_OK ? 0 : -1;
}

static int copy_setting(char *destination, size_t destination_size,
                        const unsigned char *value) {
        if (value == NULL) {
                return -1;
        }
        size_t length = strlen((const char *)value);
        if (length >= destination_size) {
                return -1;
        }
        memcpy(destination, value, length + 1);
        return 0;
}

int get_receiver_settings(ReceiverSettings *settings) {
        static const char query[] =
                "SELECT tag, value FROM config WHERE tag IN "
                "('Rx1brand', 'Rx1type', 'Rx1sn', 'Rx1port', 'Rx1biasT', 'Rx1gain')";
        enum {
                SETTING_BRAND = 1 << 0,
                SETTING_TYPE = 1 << 1,
                SETTING_SERIAL = 1 << 2,
                SETTING_PORT = 1 << 3,
                SETTING_BIAS_T = 1 << 4,
                SETTING_GAIN = 1 << 5,
                ALL_SETTINGS = (1 << 6) - 1
        };
        char bias_value[8] = {0};
        char gain_value[32] = {0};
        unsigned int found = 0;
        sqlite3 *db;
        sqlite3_stmt *stmt = NULL;

        if (settings == NULL) {
                return -1;
        }
        memset(settings, 0, sizeof(*settings));
        open_db(&db);
        if (db == NULL) {
                return -1;
        }

        int rc = sqlite3_prepare_v2(db, query, -1, &stmt, NULL);
        if (rc != SQLITE_OK) {
                fprintf(stderr, "Failed to prepare receiver settings query: %s\n",
                        sqlite3_errmsg(db));
                sqlite3_close(db);
                return -1;
        }

        while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
                const char *tag = (const char *)sqlite3_column_text(stmt, 0);
                const unsigned char *value = sqlite3_column_text(stmt, 1);
                int copy_result = 0;

                if (tag == NULL || value == NULL) {
                        rc = SQLITE_MISMATCH;
                        break;
                }
                if (strcmp(tag, "Rx1brand") == 0) {
                        copy_result = copy_setting(settings->brand,
                                                   sizeof(settings->brand), value);
                        found |= SETTING_BRAND;
                } else if (strcmp(tag, "Rx1type") == 0) {
                        copy_result = copy_setting(settings->type,
                                                   sizeof(settings->type), value);
                        found |= SETTING_TYPE;
                } else if (strcmp(tag, "Rx1sn") == 0) {
                        copy_result = copy_setting(settings->serial,
                                                   sizeof(settings->serial), value);
                        found |= SETTING_SERIAL;
                } else if (strcmp(tag, "Rx1port") == 0) {
                        char port_value[8] = {0};
                        copy_result = copy_setting(port_value, sizeof(port_value), value);
                        if (copy_result == 0 && port_value[0] != '\0' &&
                            (port_value[1] != '\0' ||
                             (port_value[0] != 'A' && port_value[0] != 'B' &&
                              port_value[0] != 'C'))) {
                                copy_result = -1;
                        }
                        if (copy_result == 0) {
                                settings->port = port_value[0];
                        }
                        found |= SETTING_PORT;
                } else if (strcmp(tag, "Rx1biasT") == 0) {
                        copy_result = copy_setting(bias_value,
                                                   sizeof(bias_value), value);
                        found |= SETTING_BIAS_T;
                } else if (strcmp(tag, "Rx1gain") == 0) {
                        copy_result = copy_setting(gain_value,
                                                   sizeof(gain_value), value);
                        found |= SETTING_GAIN;
                }
                if (copy_result != 0) {
                        rc = SQLITE_MISMATCH;
                        break;
                }
        }

        sqlite3_finalize(stmt);
        sqlite3_close(db);
        if (rc != SQLITE_DONE || found != ALL_SETTINGS) {
                fprintf(stderr, "Receiver settings are incomplete or invalid\n");
                return -1;
        }
        if (strcmp(bias_value, "0") == 0) {
                settings->bias_t = 0;
        } else if (strcmp(bias_value, "1") == 0) {
                settings->bias_t = 1;
        } else {
                fprintf(stderr, "Rx1biasT must be 0 or 1\n");
                return -1;
        }

        errno = 0;
        char *gain_end = NULL;
        double gain_db = strtod(gain_value, &gain_end);
        if (errno != 0 || gain_end == gain_value || *gain_end != '\0' ||
            !isfinite(gain_db) || gain_db < 0.0 || gain_db > 100.0) {
                fprintf(stderr, "Rx1gain must be a number between 0 and 100 dB\n");
                return -1;
        }
        settings->gain_tenth_db = (int)(gain_db * 10.0 + 0.5);

        if (settings->brand[0] == '\0') {
                if (settings->type[0] != '\0' || settings->serial[0] != '\0') {
                        fprintf(stderr, "Rx1 device brand is missing\n");
                        return -1;
                }
        } else if ((strcmp(settings->brand, "rtl-sdr") != 0 &&
                    strcmp(settings->brand, "SDRplay") != 0) ||
                   settings->type[0] == '\0') {
                fprintf(stderr, "Rx1 device selection is invalid\n");
                return -1;
        }
        return 0;
}

