#include "mso_unlock_core.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(const char *name) {
    fprintf(stderr,
            "Usage:\n"
            "  %s enroll <user|full-name-token> <fingerprint-token> [finger-suffix]\n"
            "  %s verify <linux-user> <fingerprint-token>\n"
            "  %s check-sensor\n"
            "  %s show-config\n",
            name,
            name,
            name,
            name);
}

int main(int argc, char **argv) {
    mso_config config;
    const char *local_path = getenv("MSO_UNLOCK_CONF");

    if (mso_load_config(&config, local_path) != 0) {
        fprintf(stderr, "Failed to load configuration\n");
        return 2;
    }

    if (argc < 2) {
        usage(argv[0]);
        return 1;
    }

    if (strcmp(argv[1], "show-config") == 0) {
        printf("verification_mode=%s\n", mso_mode_to_string(config.mode));
        printf("enrollment_file=%s\n", config.enrollment_file);
        printf("usb_vendor_id=0x%04x\n", config.usb_vendor_id);
        printf("usb_product_id=0x%04x\n", config.usb_product_id);
        return 0;
    }

    if (strcmp(argv[1], "check-sensor") == 0) {
        if (mso_sensor_present(&config)) {
            puts("Morpho MSO 1300-E3 detected.");
            return 0;
        }
        puts("Morpho MSO 1300-E3 not detected.");
        return 3;
    }

    if (strcmp(argv[1], "enroll") == 0) {
        char identity[256];
        const char *user;
        const char *fingerprint_token;
        const char *suffix = NULL;

        if (argc < 4 || argc > 5) {
            usage(argv[0]);
            return 1;
        }

        user = argv[2];
        fingerprint_token = argv[3];
        if (argc == 5) {
            suffix = argv[4];
        }

        if (!mso_sensor_present(&config)) {
            fprintf(stderr, "Morpho MSO 1300-E3 USB sensor not available.\n");
            return 3;
        }

        switch (mso_enroll_fingerprint(&config, user, suffix, fingerprint_token, identity, sizeof(identity))) {
            case 0:
                printf("Enrollment successful: %s\n", identity);
                return 0;
            case -2:
                fprintf(stderr, "Unknown Linux user token: %s\n", user);
                return 4;
            default:
                fprintf(stderr, "Enrollment failed.\n");
                return 5;
        }
    }

    if (strcmp(argv[1], "verify") == 0) {
        char matched[256];
        const char *linux_user;
        const char *fingerprint_token;

        if (argc != 4) {
            usage(argv[0]);
            return 1;
        }

        linux_user = argv[2];
        fingerprint_token = argv[3];

        if (!mso_sensor_present(&config)) {
            fprintf(stderr, "Morpho MSO 1300-E3 USB sensor not available.\n");
            return 3;
        }

        if (mso_verify_fingerprint(&config, linux_user, fingerprint_token, matched, sizeof(matched)) == 0) {
            printf("Verification successful via identity: %s\n", matched);
            return 0;
        }

        fprintf(stderr, "Verification failed.\n");
        return 6;
    }

    usage(argv[0]);
    return 1;
}
