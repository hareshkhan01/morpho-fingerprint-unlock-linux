#ifndef MSO_UNLOCK_CORE_H
#define MSO_UNLOCK_CORE_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MSO_MODE_STRICT = 0,
    MSO_MODE_USER,
    MSO_MODE_ANY
} mso_verify_mode;

typedef struct {
    mso_verify_mode mode;
    char enrollment_file[512];
    int usb_vendor_id;
    int usb_product_id;
} mso_config;

int mso_load_config(mso_config *config, const char *local_config_path);
int mso_sensor_present(const mso_config *config);
int mso_validate_linux_user_token(const char *token, char *resolved_user, size_t resolved_len);
int mso_enroll_fingerprint(const mso_config *config, const char *user, const char *finger_suffix, const char *fingerprint_token, char *assigned_identity, size_t assigned_len);
int mso_verify_fingerprint(const mso_config *config, const char *linux_user, const char *fingerprint_token, char *matched_identity, size_t matched_len);
const char *mso_mode_to_string(mso_verify_mode mode);

#ifdef __cplusplus
}
#endif

#endif
