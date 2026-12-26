#include <stddef.h>

typedef struct {
        char brand[32];
        char type[128];
        char serial[128];
} ReceiverDevice;

typedef struct {
        char brand[32];
        char type[128];
        char serial[128];
        char port;
        int bias_t;
        int gain_tenth_db;
} ReceiverSettings;

char *get_message_list();
void get_current_timestamp(char *cts);
char *get_message_text(unsigned int m_id);
char *get_config();
char *update_config(char* tag,char* value); 
char *get_devices();
int replace_devices_for_brand(const char *brand, const ReceiverDevice *devices,
                              size_t device_count);
int get_receiver_settings(ReceiverSettings *settings);

int add_message(char *bbbb, char *message, int freq, int error_count, int is_complete);
char *slots_plan() ;
long calculate_time_difference(char *timestamp);
void free_json_str(char *json_str);
void purge_old_messages();


