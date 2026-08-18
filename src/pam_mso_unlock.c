#include "mso_unlock_core.h"

#include <security/pam_appl.h>
#include <security/pam_modules.h>
#include <security/pam_ext.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <syslog.h>

static void cleanup_identity(pam_handle_t *pamh, void *data, int error_status) {
    (void)pamh;
    (void)error_status;
    free(data);
}

static int converse(pam_handle_t *pamh, int style, const char *prompt, char **response) {
    const struct pam_conv *conv;
    struct pam_message msg;
    const struct pam_message *msgp;
    struct pam_response *resp = NULL;

    if (pam_get_item(pamh, PAM_CONV, (const void **)&conv) != PAM_SUCCESS || !conv || !conv->conv) {
        return PAM_CONV_ERR;
    }

    msg.msg_style = style;
    msg.msg = prompt;
    msgp = &msg;

    if (conv->conv(1, &msgp, &resp, conv->appdata_ptr) != PAM_SUCCESS || !resp) {
        return PAM_CONV_ERR;
    }

    if (response) {
        *response = resp->resp;
    } else {
        free(resp->resp);
    }
    free(resp);
    return PAM_SUCCESS;
}

PAM_EXTERN int pam_sm_authenticate(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    (void)flags;

    mso_config config;
    const char *pam_user = NULL;
    char *token = NULL;
    char identity[256];
    const char *local_conf = NULL;
    int i;

    for (i = 0; i < argc; ++i) {
        if (strncmp(argv[i], "config=", 7) == 0) {
            local_conf = argv[i] + 7;
        }
    }

    if (mso_load_config(&config, local_conf) != 0) {
        pam_syslog(pamh, LOG_ERR, "mso_unlock: unable to load config");
        return PAM_AUTHINFO_UNAVAIL;
    }

    if (!mso_sensor_present(&config)) {
        pam_syslog(pamh, LOG_WARNING, "mso_unlock: biometric sensor unavailable");
        return PAM_AUTHINFO_UNAVAIL;
    }

    if (pam_get_user(pamh, &pam_user, NULL) != PAM_SUCCESS || !pam_user) {
        return PAM_USER_UNKNOWN;
    }

    if (converse(pamh, PAM_PROMPT_ECHO_OFF, "Fingerprint token: ", &token) != PAM_SUCCESS || !token) {
        return PAM_AUTH_ERR;
    }

    if (mso_verify_fingerprint(&config, pam_user, token, identity, sizeof(identity)) == 0) {
        pam_set_data(pamh, "mso_unlock.identity", strdup(identity), cleanup_identity);
        free(token);
        return PAM_SUCCESS;
    }

    free(token);
    return PAM_AUTH_ERR;
}

PAM_EXTERN int pam_sm_setcred(pam_handle_t *pamh, int flags, int argc, const char **argv) {
    (void)pamh;
    (void)flags;
    (void)argc;
    (void)argv;
    return PAM_SUCCESS;
}
