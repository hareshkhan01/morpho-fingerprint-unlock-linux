/*
 * mso_unlock.c — Biometric Unlock Utility for Morpho MSO 1300-E3
 *
 * Usage:
 *   mso_unlock --init-db           Initialize database on device
 *   mso_unlock --enroll <username> Enroll fingerprint for user
 *   mso_unlock --identify          Scan finger & exit 0 if matched (for PAM)
 *   mso_unlock --list              List enrolled users
 *   mso_unlock --erase             Clear device database
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "libMSO.h"
#include "libMSO_Def.h"
#include "Ilv_definitions.h"
#include "SpIlv.h"

#define TIMEOUT_DEFAULT 10 /* 10 seconds */

/* Callback for async messages (finger touch guidance) */
static I AsyncCallback(PVOID i_pv_Context, I i_us_I, PVOID i_puc_ILV_ReceiveBuffer)
{
    UC *pVal = ILV_GetV((UC *)i_puc_ILV_ReceiveBuffer);
    if (!pVal) return 0;

    UC l_uc_Status = *pVal;
    switch (l_uc_Status)
    {
    case 0x01:
        printf(" -> Move finger down...\n");
        fflush(stdout);
        break;
    case 0x02:
        printf(" -> Move finger up...\n");
        fflush(stdout);
        break;
    case 0x03:
        printf(" -> Move finger left...\n");
        fflush(stdout);
        break;
    case 0x04:
        printf(" -> Move finger right...\n");
        fflush(stdout);
        break;
    case 0x05:
        printf(" -> Press harder...\n");
        fflush(stdout);
        break;
    case 0x06:
        printf(" -> Latent print detected, remove finger...\n");
        fflush(stdout);
        break;
    case 0x07:
        printf(" -> Remove finger...\n");
        fflush(stdout);
        break;
    case 0x08:
        printf(" -> Place finger on sensor...\n");
        fflush(stdout);
        break;
    default:
        break;
    }
    return 0;
}

static MORPHO_HANDLE ConnectDevice(void)
{
    MORPHO_HANDLE hDevice = NULL;
    PT_MSO_USB_DEVICE_PROPERTIES pDevProps = NULL;
    UL nbDevices = 0;
    I ret;

    ret = MSO_Usb_EnumDevices(&pDevProps, &nbDevices);
    if (ret != RETURN_NO_ERROR || nbDevices == 0)
    {
        fprintf(stderr, "Error: No MorphoSmart USB device found (ret=%d)\n", ret);
        return NULL;
    }

    /* Connect using serial number of first device */
    char *serial = (char *)pDevProps[0].m_puc_SerialNumber;
    ret = MSO_InitCom(&hDevice, COM_USB, serial, 0);

    MSO_Usb_ReleaseEnumDevices(&pDevProps, nbDevices);

    if (ret != RETURN_NO_ERROR || hDevice == NULL)
    {
        fprintf(stderr, "Error: Failed to connect to device (ret=%d)\n", ret);
        return NULL;
    }

    /* Register callback for finger placement messages */
    MSO_RegisterAsyncILV(hDevice, ILV_ASYNC_MESSAGE, AsyncCallback, NULL);

    return hDevice;
}

static int CmdInitDb(MORPHO_HANDLE hDevice)
{
    UC status = 0;
    T_FIELD addField[1];
    memset(&addField, 0, sizeof(addField));

    addField[0].m_us_FieldMaxSize = 32;
    snprintf((char *)addField[0].m_auc_FieldName, sizeof(addField[0].m_auc_FieldName), "User");
    addField[0].m_uc_Right = PUBLIC;

    UC fingerNb = 0;
    UL maxRecord = 0;
    UL currentRecord = 0;
    UL dbAddFieldNb = 1;
    T_FIELD existingFields[2];
    memset(existingFields, 0, sizeof(existingFields));
    UL embeddedErr = 0;

    I configRet = MSO_BioDB_GetBaseConfig(hDevice, 0, &fingerNb, &maxRecord, &currentRecord, &dbAddFieldNb, existingFields, NULL, &status, &embeddedErr);
    if (configRet == 0 && status == 0 && dbAddFieldNb != 1)
    {
        printf("Notice: Device database schema incompatible (fields=%u). Recreating DB...\n", dbAddFieldNb);
        UL emb = 0;
        MSO_BioDB_DestroyDb(hDevice, 0, &status, &emb);
    }

    /* Create DB index 0: max 100 users, 1 finger per user, 1 additional field (Username) */
    I ret = MSO_BioDB_CreateDb(hDevice, 0, 100, 1, 0, 1, (PT_FIELD)&addField, &status);
    if (ret == 0 && status == 0)
    {
        printf("Database created successfully!\n");
        return 0;
    }
    else if (status == ILVERR_BASE_ALREADY_EXISTS)
    {
        printf("Database ready/exist.\n");
        return 0;
    }
    else
    {
        fprintf(stderr, "Failed to create database (ret=%d, status=0x%02X)\n", ret, status);
        return 1;
    }
}

static int CmdEnroll(MORPHO_HANDLE hDevice, const char *username)
{
    UC status = 0;
    UC enrollStatus = 0;
    UL userDbIndex = 0;
    T_BUF addField[2];
    UC bufUserID[32];
    UC bufUsername[32];

    /* Make sure database exists first */
    CmdInitDb(hDevice);

    UC fingerNb = 0;
    UL maxRecord = 0;
    UL currentRecord = 0;
    UL dbAddFieldNb = 1;
    T_FIELD existingFields[2];
    memset(existingFields, 0, sizeof(existingFields));

    I configRet = MSO_BioDB_GetBaseConfig(hDevice, 0, &fingerNb, &maxRecord, &currentRecord, &dbAddFieldNb, existingFields, NULL, &status, NULL);
    if (configRet == 0 && status == 0)
    {
        printf("[DB CONFIG] Hardware DB index 0 expects %u additional fields.\n", dbAddFieldNb);
    }
    else
    {
        dbAddFieldNb = 1;
    }

    char finalUsername[32];
    snprintf(finalUsername, sizeof(finalUsername), "%s", username);

    /* Check if username already exists in DB, auto-append suffix (_2, _3, etc.) */
    if (dbAddFieldNb > 0)
    {
        T_TRANSPORT_PUBLIC_LIST_FIELD fields[100];
        UC buffers[100][32];
        UL count = 100;
        for (UL i = 0; i < count; i++)
        {
            memset(buffers[i], 0, sizeof(buffers[i]));
            fields[i].m_puc_Data = buffers[i];
            fields[i].m_ul_DataLenght = sizeof(buffers[i]);
        }

        I listRet = MSO_BioDB_GetPublicListData(hDevice, 0, 0, &count, fields, &status);
        if (listRet == 0 && status == 0 && count > 0)
        {
            int matchCount = 0;
            for (UL i = 0; i < count; i++)
            {
                const char *existing = (char *)fields[i].m_puc_Data;
                if (strcasecmp(existing, username) == 0 ||
                    (strncasecmp(existing, username, strlen(username)) == 0 && existing[strlen(username)] == '_'))
                {
                    matchCount++;
                }
            }
            if (matchCount > 0)
            {
                snprintf(finalUsername, sizeof(finalUsername), "%s_%d", username, matchCount + 1);
                printf("Notice: User '%s' already enrolled. Saving as '%s'.\n", username, finalUsername);
            }
        }
    }

    memset(bufUserID, 0, sizeof(bufUserID));
    memset(bufUsername, 0, sizeof(bufUsername));
    snprintf((char *)bufUserID, sizeof(bufUserID), "%s", finalUsername);
    snprintf((char *)bufUsername, sizeof(bufUsername), "%s", finalUsername);

    addField[0].m_ul_Size = strlen((char *)bufUserID) + 1;
    addField[0].m_puc_Buf = bufUserID;

    addField[1].m_ul_Size = strlen((char *)bufUsername) + 1;
    addField[1].m_puc_Buf = bufUsername;

    UC totalEnrollFields = 1 + dbAddFieldNb;

    printf("\n=== ENROLLING FINGERPRINT FOR USER: %s ===\n", finalUsername);
    printf("Please place your finger on the sensor when prompted.\n\n");

    /* Enroll: 1 finger, save record, pass 1 + dbAddFieldNb fields */
    I ret = MSO_Bio_Enroll(hDevice,
                            0,                      /* DB index 0 */
                            TIMEOUT_DEFAULT,        /* Timeout 10s */
                            0,                      /* Enrollment type */
                            1,                      /* 1 finger */
                            1,                      /* Save record */
                            0,                      /* PK type */
                            totalEnrollFields,      /* 1 UserID + dbAddFieldNb */
                            (PT_BUF)&addField,
                            ILV_ASYNC_MESSAGE,
                            NULL, NULL,             /* Export PK / Export Image */
                            &enrollStatus,
                            &userDbIndex,
                            &status);

    if (ret == 0 && status == 0)
    {
        printf("\n[SUCCESS] Fingerprint enrolled successfully for '%s' (DB Index: %u)\n", username, userDbIndex);
        return 0;
    }
    else
    {
        fprintf(stderr, "\n[FAILED] Enrollment failed (ret=%d, status=0x%02X, enrollStatus=%d)\n",
                ret, status, enrollStatus);
        return 1;
    }
}



#include <pwd.h>

typedef struct {
    char mode[32];           /* "any" or "strict" / "user" */
    int max_attempts;        /* default: 3 */
    char allowed_users[256]; /* optional comma-separated list */
} UnlockConfig;

static void LoadConfig(UnlockConfig *cfg)
{
    strcpy(cfg->mode, "any");
    cfg->max_attempts = 3;
    cfg->allowed_users[0] = '\0';

    /* Environment variable overrides config file if set */
    const char *envMode = getenv("MSO_UNLOCK_MODE");
    if (envMode && strlen(envMode) > 0)
    {
        strncpy(cfg->mode, envMode, sizeof(cfg->mode) - 1);
    }

    const char *paths[] = {
        "mso_unlock.conf",
        "/etc/mso_unlock.conf",
        NULL
    };

    FILE *f = NULL;
    for (int i = 0; paths[i] != NULL; i++)
    {
        f = fopen(paths[i], "r");
        if (f) break;
    }

    if (!f) return;

    char line[256];
    while (fgets(line, sizeof(line), f))
    {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '#' || *p == '\n' || *p == '\r' || *p == '\0') continue;

        char key[64] = {0};
        char val[192] = {0};
        if (sscanf(p, "%63[^=]=%191[^\r\n]", key, val) == 2)
        {
            char *kEnd = key + strlen(key) - 1;
            while (kEnd > key && (*kEnd == ' ' || *kEnd == '\t')) { *kEnd = '\0'; kEnd--; }
            char *vStart = val;
            while (*vStart == ' ' || *vStart == '\t') vStart++;

            if (!envMode && strcasecmp(key, "MODE") == 0)
            {
                memset(cfg->mode, 0, sizeof(cfg->mode));
                strncpy(cfg->mode, vStart, sizeof(cfg->mode) - 1);
            }
            else if (strcasecmp(key, "MAX_ATTEMPTS") == 0)
            {
                int att = atoi(vStart);
                if (att > 0 && att <= 10) cfg->max_attempts = att;
            }
            else if (strcasecmp(key, "ALLOWED_USERS") == 0)
            {
                memset(cfg->allowed_users, 0, sizeof(cfg->allowed_users));
                strncpy(cfg->allowed_users, vStart, sizeof(cfg->allowed_users) - 1);
            }
        }
    }
    fclose(f);
}

static int IsNameMatch(const char *nameToken, const char *matchedUser)
{
    if (!nameToken || strlen(nameToken) == 0 || !matchedUser || strlen(matchedUser) == 0)
        return 0;

    size_t nameLen = strlen(nameToken);
    size_t matchLen = strlen(matchedUser);

    /* Exact match */
    if (strcasecmp(nameToken, matchedUser) == 0)
        return 1;

    /* Prefix match (e.g. nameToken="haresh", matchedUser="haresh_rev" or "haresh_index") */
    if (matchLen > nameLen && strncasecmp(nameToken, matchedUser, nameLen) == 0)
    {
        char delim = matchedUser[nameLen];
        if (delim == '_' || delim == '-' || delim == ' ')
            return 1;
    }

    /* Suffix match (e.g. nameToken="haresh", matchedUser="rev_haresh") */
    if (matchLen > nameLen && strcasecmp(matchedUser + (matchLen - nameLen), nameToken) == 0)
    {
        char delim = matchedUser[matchLen - nameLen - 1];
        if (delim == '_' || delim == '-' || delim == ' ')
            return 1;
    }

    return 0;
}

static int IsPamUserMatch(const char *pamUser, const char *matchedUser, const char *allowedList)
{
    if (allowedList && strlen(allowedList) > 0)
    {
        char buf[256];
        snprintf(buf, sizeof(buf), "%s", allowedList);
        char *token = strtok(buf, ", ");
        while (token)
        {
            if (IsNameMatch(token, matchedUser))
                return 1;
            token = strtok(NULL, ", ");
        }
    }

    if (!pamUser || strlen(pamUser) == 0 || !matchedUser || strlen(matchedUser) == 0)
        return 1;

    /* 1. Check against PAM_USER (e.g. "hkhan") */
    if (IsNameMatch(pamUser, matchedUser))
        return 1;

    /* 2. Check against GECOS / Real Name from system accounts (e.g. "Haresh Khan") */
    struct passwd *pw = getpwnam(pamUser);
    if (pw && pw->pw_gecos && strlen(pw->pw_gecos) > 0)
    {
        char gecosBuf[128];
        snprintf(gecosBuf, sizeof(gecosBuf), "%s", pw->pw_gecos);

        char *token = strtok(gecosBuf, " ,");
        while (token)
        {
            if (IsNameMatch(token, matchedUser))
                return 1;
            token = strtok(NULL, " ,");
        }
    }

    return 0;
}

static int CmdIdentify(MORPHO_HANDLE hDevice, const UnlockConfig *config)
{
    int max_attempts = config->max_attempts > 0 ? config->max_attempts : 3;
    int is_strict_mode = (strcasecmp(config->mode, "strict") == 0 || strcasecmp(config->mode, "user") == 0);

    for (int attempt = 1; attempt <= max_attempts; attempt++)
    {
        UC status = 0;
        UC matchingResult = 0xFF;
        UL userDbIndex = 0;
        UL addFieldNb = 1;
        UL score = 0;

        T_BUF bufUserId;
        UC userId[32];
        T_BUF addField[1];
        UC username[32];

        memset(userId, 0, sizeof(userId));
        memset(username, 0, sizeof(username));
        bufUserId.m_puc_Buf = userId;
        bufUserId.m_ul_Size = sizeof(userId);
        addField[0].m_puc_Buf = username;
        addField[0].m_ul_Size = sizeof(username);

        printf("\n[Attempt %d/%d] Scan finger to unlock (Mode: %s)...\n",
               attempt, max_attempts, is_strict_mode ? "strict" : "any");
        fflush(stdout);

        I ret = MSO_Bio_Identify(hDevice,
                                 0,                   /* DB index 0 */
                                 TIMEOUT_DEFAULT,     /* Timeout 10s */
                                 5,                   /* Threshold matching score */
                                 ILV_ASYNC_MESSAGE,   /* Async events */
                                 &matchingResult,
                                 &userDbIndex,
                                 &bufUserId,
                                 &addFieldNb,
                                 (PT_BUF)&addField,
                                 &score,
                                 &status);

        if (ret == 0 && status == 0 && matchingResult == ILVSTS_HIT)
        {
            const char *matchedUser = userId[0] ? (char *)userId : "";
            const char *pamUser = getenv("PAM_USER");
            if (!pamUser || strlen(pamUser) == 0)
            {
                pamUser = getenv("USER");
            }

            printf("\n[MATCH] Fingerprint matched user: '%s' (Index: %u, Score: %u)\n",
                   matchedUser[0] ? matchedUser : "Enrolled User", userDbIndex, score);

            if (is_strict_mode && pamUser && strlen(pamUser) > 0 && matchedUser[0] != '\0')
            {
                if (!IsPamUserMatch(pamUser, matchedUser, config->allowed_users))
                {
                    fprintf(stderr, "[PAM FAIL] Scanned finger '%s' does not match PAM user '%s'\n",
                            matchedUser, pamUser);
                    if (attempt < max_attempts)
                    {
                        printf("User mismatch. Please scan a finger belonging to '%s'. Retrying...\n", pamUser);
                        sleep(1);
                        continue;
                    }
                    return 1;
                }
            }
            return 0; /* SUCCESS */
        }
        else
        {
            if (attempt < max_attempts)
            {
                printf("\n[NO MATCH] Biometric authentication failed (Attempt %d/%d). Retrying...\n",
                       attempt, max_attempts);
                sleep(1);
            }
            else
            {
                printf("\n[NO MATCH] Biometric authentication failed after %d attempts.\n", max_attempts);
            }
        }
    }

    return 1; /* FAILURE for PAM / CLI */
}

static int CmdList(MORPHO_HANDLE hDevice)
{
    UC fingerNb = 0;
    UL maxRecord = 0;
    UL currentRecord = 0;
    UL addFieldNb = 1;
    T_FIELD addField[1];
    UC normalizedPk = 0;
    UC status = 0;
    UL embeddedError = 0;

    memset(&addField, 0, sizeof(addField));

    I ret = MSO_BioDB_GetBaseConfig(hDevice, 0, &fingerNb, &maxRecord, &currentRecord,
                                    &addFieldNb, (PT_FIELD)&addField, &normalizedPk,
                                    &status, &embeddedError);

    if (ret == 0 && status == 0)
    {
        printf("\n=== MSO Device Database Config ===\n");
        printf("Enrolled Users: %u / %u\n", currentRecord, maxRecord);
        printf("Fingers per user: %u\n", fingerNb);

        if (currentRecord > 0)
        {
            T_TRANSPORT_PUBLIC_LIST_FIELD fields[100];
            UC buffers[100][32];
            UL count = 100;
            for (UL i = 0; i < count; i++)
            {
                memset(buffers[i], 0, sizeof(buffers[i]));
                fields[i].m_puc_Data = buffers[i];
                fields[i].m_ul_DataLenght = sizeof(buffers[i]);
            }

            ret = MSO_BioDB_GetPublicListData(hDevice, 0, 0, &count, fields, &status);
            if (ret == 0 && status == 0)
            {
                printf("\nEnrolled User Records:\n");
                for (UL i = 0; i < count; i++)
                {
                    printf(" [%u] Index: %u | Enrolled Username: '%s'\n",
                           i + 1, fields[i].m_ul_UserIndex, (char *)fields[i].m_puc_Data);
                }
            }
        }
        return 0;
    }
    else
    {
        fprintf(stderr, "Failed to get DB config (ret=%d, status=0x%02X)\n", ret, status);
        return 1;
    }
}

static int CmdErase(MORPHO_HANDLE hDevice)
{
    UC status = 0;
    UL embeddedError = 0;

    I ret = MSO_BioDB_EraseDb(hDevice, 0, &status, &embeddedError);
    if (ret == 0 && status == 0)
    {
        printf("All enrolled fingerprints erased from device.\n");
        return 0;
    }
    else
    {
        fprintf(stderr, "Failed to erase DB (ret=%d, status=0x%02X)\n", ret, status);
        return 1;
    }
}

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        printf("Usage:\n");
        printf("  mso_unlock --init-db                   Initialize fingerprint database\n");
        printf("  mso_unlock --enroll <username>         Enroll fingerprint\n");
        printf("  mso_unlock --identify [--mode <any|strict>] [--max-attempts <N>]\n");
        printf("                                         Scan finger & authenticate\n");
        printf("  mso_unlock --list                      List database status\n");
        printf("  mso_unlock --erase                     Erase all enrolled fingerprints\n");
        return 1;
    }

    UnlockConfig config;
    LoadConfig(&config);

    /* Parse optional CLI flags for --identify */
    for (int i = 2; i < argc; i++)
    {
        if (strcmp(argv[i], "--mode") == 0 && i + 1 < argc)
        {
            strncpy(config.mode, argv[++i], sizeof(config.mode) - 1);
        }
        else if (strcmp(argv[i], "--max-attempts") == 0 && i + 1 < argc)
        {
            int att = atoi(argv[++i]);
            if (att > 0 && att <= 10) config.max_attempts = att;
        }
    }

    MORPHO_HANDLE hDevice = ConnectDevice();
    if (!hDevice)
    {
        return 2;
    }

    int res = 1;
    if (strcmp(argv[1], "--init-db") == 0)
    {
        res = CmdInitDb(hDevice);
    }
    else if (strcmp(argv[1], "--enroll") == 0 && argc >= 3)
    {
        for (int i = 0; i < 3; i++) {
            res = CmdEnroll(hDevice, argv[2]);
            if (res == 0) {
                break;
            } else {
                printf("Enrollment failed. Please try again.\n");
            }
        }
    }
    else if (strcmp(argv[1], "--identify") == 0)
    {
        res = CmdIdentify(hDevice, &config);
    }
    else if (strcmp(argv[1], "--list") == 0)
    {
        res = CmdList(hDevice);
    }
    else if (strcmp(argv[1], "--erase") == 0)
    {
        res = CmdErase(hDevice);
    }
    else
    {
        fprintf(stderr, "Unknown command option\n");
        res = 1;
    }

    MSO_CloseCom(&hDevice);
    return res;
}
