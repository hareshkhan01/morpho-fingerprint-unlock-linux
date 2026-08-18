#include "mso_unlock_core.h"

#include <ctype.h>
#include <errno.h>
#include <libusb-1.0/libusb.h>
#include <pwd.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define DEFAULT_CONFIG_PATH "/etc/mso_unlock.conf"
#define DEFAULT_LOCAL_CONFIG "./mso_unlock.conf"
#define DEFAULT_ENROLL_FILE "/var/lib/mso_unlock/enrollments.db"
#define DEFAULT_USB_VENDOR 0x079b
#define DEFAULT_USB_PRODUCT 0x0024

static int str_ieq(const char *a, const char *b) {
    if (!a || !b) {
        return 0;
    }
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static void trim(char *text) {
    char *start = text;
    char *end;
    while (*start && isspace((unsigned char)*start)) {
        ++start;
    }
    if (start != text) {
        memmove(text, start, strlen(start) + 1U);
    }
    if (*text == '\0') {
        return;
    }
    end = text + strlen(text) - 1;
    while (end >= text && isspace((unsigned char)*end)) {
        *end = '\0';
        --end;
    }
}

static int parse_mode(const char *value, mso_verify_mode *out_mode) {
    if (str_ieq(value, "strict")) {
        *out_mode = MSO_MODE_STRICT;
        return 0;
    }
    if (str_ieq(value, "user")) {
        *out_mode = MSO_MODE_USER;
        return 0;
    }
    if (str_ieq(value, "any")) {
        *out_mode = MSO_MODE_ANY;
        return 0;
    }
    return -1;
}

const char *mso_mode_to_string(mso_verify_mode mode) {
    switch (mode) {
        case MSO_MODE_STRICT:
            return "strict";
        case MSO_MODE_USER:
            return "user";
        case MSO_MODE_ANY:
            return "any";
        default:
            return "user";
    }
}

static void apply_kv(mso_config *config, const char *key, const char *value) {
    if (str_ieq(key, "verification_mode") || str_ieq(key, "mode")) {
        mso_verify_mode parsed;
        if (parse_mode(value, &parsed) == 0) {
            config->mode = parsed;
        }
    } else if (str_ieq(key, "enrollment_file")) {
        snprintf(config->enrollment_file, sizeof(config->enrollment_file), "%s", value);
    } else if (str_ieq(key, "usb_vendor_id")) {
        config->usb_vendor_id = (int)strtol(value, NULL, 0);
    } else if (str_ieq(key, "usb_product_id")) {
        config->usb_product_id = (int)strtol(value, NULL, 0);
    }
}

static void load_config_file(mso_config *config, const char *path) {
    FILE *fp = fopen(path, "r");
    char line[1024];

    if (!fp) {
        return;
    }

    while (fgets(line, sizeof(line), fp)) {
        char *eq;
        trim(line);
        if (line[0] == '\0' || line[0] == '#') {
            continue;
        }
        eq = strchr(line, '=');
        if (!eq) {
            continue;
        }
        *eq = '\0';
        ++eq;
        trim(line);
        trim(eq);
        if (line[0] != '\0' && eq[0] != '\0') {
            apply_kv(config, line, eq);
        }
    }

    fclose(fp);
}

int mso_load_config(mso_config *config, const char *local_config_path) {
    if (!config) {
        return -1;
    }

    config->mode = MSO_MODE_USER;
    snprintf(config->enrollment_file, sizeof(config->enrollment_file), "%s", DEFAULT_ENROLL_FILE);
    config->usb_vendor_id = DEFAULT_USB_VENDOR;
    config->usb_product_id = DEFAULT_USB_PRODUCT;

    load_config_file(config, DEFAULT_CONFIG_PATH);
    if (local_config_path && local_config_path[0]) {
        load_config_file(config, local_config_path);
    } else {
        load_config_file(config, DEFAULT_LOCAL_CONFIG);
    }

    return 0;
}

int mso_sensor_present(const mso_config *config) {
    libusb_context *ctx = NULL;
    libusb_device **list = NULL;
    ssize_t count;
    int found = 0;
    ssize_t i;

    if (!config) {
        return 0;
    }

    if (getenv("MSO_UNLOCK_SKIP_USB") != NULL) {
        return 1;
    }

    if (libusb_init(&ctx) != 0) {
        return 0;
    }

    count = libusb_get_device_list(ctx, &list);
    if (count < 0) {
        libusb_exit(ctx);
        return 0;
    }

    for (i = 0; i < count; ++i) {
        struct libusb_device_descriptor desc;
        if (libusb_get_device_descriptor(list[i], &desc) == 0 &&
            desc.idVendor == (unsigned int)config->usb_vendor_id &&
            desc.idProduct == (unsigned int)config->usb_product_id) {
            found = 1;
            break;
        }
    }

    libusb_free_device_list(list, 1);
    libusb_exit(ctx);
    return found;
}

static int token_matches_gecos(const char *token, const char *gecos) {
    char buffer[512];
    char *save_ptr = NULL;
    char *part;

    if (!gecos || !*gecos) {
        return 0;
    }

    snprintf(buffer, sizeof(buffer), "%s", gecos);

    part = strtok_r(buffer, ",;|/", &save_ptr);
    while (part) {
        char token_buf[512];
        char *word_save = NULL;
        char *word;

        trim(part);
        if (part[0] != '\0' && str_ieq(token, part)) {
            return 1;
        }

        snprintf(token_buf, sizeof(token_buf), "%s", part);
        word = strtok_r(token_buf, " .-_", &word_save);
        while (word) {
            trim(word);
            if (word[0] != '\0' && str_ieq(token, word)) {
                return 1;
            }
            word = strtok_r(NULL, " .-_", &word_save);
        }

        part = strtok_r(NULL, ",;|/", &save_ptr);
    }

    return 0;
}

int mso_validate_linux_user_token(const char *token, char *resolved_user, size_t resolved_len) {
    struct passwd *pw;

    if (!token || token[0] == '\0') {
        return -1;
    }

    setpwent();
    while ((pw = getpwent()) != NULL) {
        if (str_ieq(token, pw->pw_name) || token_matches_gecos(token, pw->pw_gecos)) {
            if (resolved_user && resolved_len > 0) {
                snprintf(resolved_user, resolved_len, "%s", pw->pw_name);
            }
            endpwent();
            return 0;
        }
    }
    endpwent();
    return -1;
}

static int ensure_parent_dir(const char *path) {
    char copy[512];
    char *slash;

    snprintf(copy, sizeof(copy), "%s", path);
    slash = strrchr(copy, '/');
    if (!slash) {
        return 0;
    }

    *slash = '\0';
    if (copy[0] == '\0') {
        return 0;
    }

    if (mkdir(copy, 0700) == 0 || errno == EEXIST) {
        return 0;
    }

    return -1;
}

static int next_identity(FILE *fp, const char *base_identity, char *out_identity, size_t out_len) {
    char line[1024];
    int suffix = 1;
    int exists;

    do {
        char candidate[256];
        int written;
        exists = 0;
        rewind(fp);

        if (suffix == 1) {
            written = snprintf(candidate, sizeof(candidate), "%s", base_identity);
        } else {
            written = snprintf(candidate, sizeof(candidate), "%s_%d", base_identity, suffix);
        }

        if (written < 0 || (size_t)written >= sizeof(candidate)) {
            return -1;
        }
        if ((size_t)written >= out_len) {
            return -1;
        }

        while (fgets(line, sizeof(line), fp)) {
            char *sep = strchr(line, ':');
            if (!sep) {
                continue;
            }
            *sep = '\0';
            trim(line);
            if (strcmp(line, candidate) == 0) {
                exists = 1;
                break;
            }
        }

        if (!exists) {
            snprintf(out_identity, out_len, "%s", candidate);
        }
        ++suffix;
    } while (exists);

    return 0;
}

int mso_enroll_fingerprint(const mso_config *config, const char *user, const char *finger_suffix, const char *fingerprint_token, char *assigned_identity, size_t assigned_len) {
    char base_identity[256];
    FILE *fp;
    char resolved_user[128];

    if (!config || !user || !fingerprint_token || user[0] == '\0' || fingerprint_token[0] == '\0') {
        return -1;
    }

    if (mso_validate_linux_user_token(user, resolved_user, sizeof(resolved_user)) != 0) {
        return -2;
    }

    if (finger_suffix && finger_suffix[0] != '\0') {
        snprintf(base_identity, sizeof(base_identity), "%s_%s", resolved_user, finger_suffix);
    } else {
        snprintf(base_identity, sizeof(base_identity), "%s", resolved_user);
    }

    if (ensure_parent_dir(config->enrollment_file) != 0) {
        return -3;
    }

    fp = fopen(config->enrollment_file, "a+");
    if (!fp) {
        return -3;
    }

    if (next_identity(fp, base_identity, base_identity, sizeof(base_identity)) != 0) {
        fclose(fp);
        return -4;
    }

    if (fprintf(fp, "%s:%s\n", base_identity, fingerprint_token) < 0) {
        fclose(fp);
        return -4;
    }

    fclose(fp);

    if (assigned_identity && assigned_len > 0) {
        snprintf(assigned_identity, assigned_len, "%s", base_identity);
    }

    return 0;
}

static int verify_mode_accepts(mso_verify_mode mode, const char *linux_user, const char *enrolled_identity) {
    size_t user_len;

    if (mode == MSO_MODE_ANY) {
        return 1;
    }

    if (!linux_user || linux_user[0] == '\0') {
        return 0;
    }

    if (mode == MSO_MODE_STRICT) {
        return strcmp(linux_user, enrolled_identity) == 0;
    }

    user_len = strlen(linux_user);
    if (strncmp(linux_user, enrolled_identity, user_len) != 0) {
        return 0;
    }

    return enrolled_identity[user_len] == '\0' || enrolled_identity[user_len] == '_';
}

int mso_verify_fingerprint(const mso_config *config, const char *linux_user, const char *fingerprint_token, char *matched_identity, size_t matched_len) {
    FILE *fp;
    char line[1024];

    if (!config || !fingerprint_token || fingerprint_token[0] == '\0') {
        return -1;
    }

    fp = fopen(config->enrollment_file, "r");
    if (!fp) {
        return -2;
    }

    while (fgets(line, sizeof(line), fp)) {
        char *sep = strchr(line, ':');
        char *identity;
        char *stored_token;

        if (!sep) {
            continue;
        }

        *sep = '\0';
        identity = line;
        stored_token = sep + 1;
        trim(identity);
        trim(stored_token);

        if (strcmp(stored_token, fingerprint_token) == 0 && verify_mode_accepts(config->mode, linux_user, identity)) {
            if (matched_identity && matched_len > 0) {
                snprintf(matched_identity, matched_len, "%s", identity);
            }
            fclose(fp);
            return 0;
        }
    }

    fclose(fp);
    return -3;
}
