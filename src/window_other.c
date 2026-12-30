// Windows and Linux have a title bar of their own, and no menu bar. See src/window_mac.m.
#include <stdbool.h>
#include <stddef.h>

void transfuse_window_zoom(void) {}
void transfuse_window_start(void) {}
bool transfuse_window_doubled(float *x, float *y, float *w) { return false; }
bool transfuse_window_settings(void) { return false; }

#ifdef _WIN32
#include <windows.h>
#pragma comment(lib, "advapi32")

// Blood's ui package wakes the app when this changes.
bool transfuse_window_light(void) {
    DWORD light = 0, size = sizeof light;
    return !RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"AppsUseLightTheme", RRF_RT_REG_DWORD, NULL, &light, &size) && light;
}

// Windows gives an app with a window no terminal, so this joins the one that started it. If the output goes to a
// file or another program, it stays that way.
void transfuse_window_console(void) {
    const DWORD ids[2] = { STD_OUTPUT_HANDLE, STD_ERROR_HANDLE };
    HANDLE had[2];
    for (int i = 0; i < 2; i++) {
        had[i] = GetStdHandle(ids[i]);
        if (had[i] == INVALID_HANDLE_VALUE || GetFileType(had[i]) == FILE_TYPE_UNKNOWN) had[i] = NULL;
    }
    AttachConsole(ATTACH_PARENT_PROCESS);
    for (int i = 0; i < 2; i++) {
        HANDLE h = had[i] ? had[i] : CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) SetStdHandle(ids[i], h);
    }
}

#include <wincrypt.h>
#include <ncrypt.h>
#pragma comment(lib, "crypt32")
#pragma comment(lib, "ncrypt")

static HCERTSTORE own_store(void) {
    return CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0, CERT_SYSTEM_STORE_CURRENT_USER, L"Transfuse");
}

static bool has_saved_key(PCCERT_CONTEXT c) {
    DWORD n = 0;
    return CertGetCertificateContextProperty(c, CERT_KEY_PROV_INFO_PROP_ID, NULL, &n);
}

static void delete_key(PCCERT_CONTEXT c) {
    HCRYPTPROV_OR_NCRYPT_KEY_HANDLE key;
    DWORD kind;
    BOOL ours;
    if (has_saved_key(c) && CryptAcquireCertificatePrivateKey(c, CRYPT_ACQUIRE_ONLY_NCRYPT_KEY_FLAG | CRYPT_ACQUIRE_SILENT_FLAG, NULL, &key, &kind, &ours))
        NCryptDeleteKey(key, NCRYPT_SILENT_FLAG);
}

// See src/keys.blood. Windows takes the file in twice: once in memory, to see whether the store has its certificate, and once to keep it.
int transfuse_keys_load(const unsigned char *path, size_t n, const unsigned char *pass, size_t pass_n, unsigned char *print, size_t print_n) {
    // Such a file is a few KB.
    static BYTE file[1 << 20];
    static wchar_t name[32768];
    wchar_t word[512] = { 0 };
    CRYPT_DATA_BLOB blob = { 0, file };
    int length = MultiByteToWideChar(CP_UTF8, 0, (const char *)path, (int)n, name, 32767);
    name[length] = 0;
    HANDLE from = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (from == INVALID_HANDLE_VALUE) return 2;
    BOOL got = ReadFile(from, file, sizeof file, &blob.cbData, NULL);
    CloseHandle(from);
    if (!got || !PFXIsPFXBlob(&blob)) return 2;
    if (pass_n && !MultiByteToWideChar(CP_UTF8, 0, (const char *)pass, (int)pass_n, word, 511)) return 1;
    const wchar_t *with = word;
    HCERTSTORE read = PFXImportCertStore(&blob, with, PKCS12_ALWAYS_CNG_KSP | PKCS12_NO_PERSIST_KEY);
    // No passphrase can also mean none at all.
    if (!read && !pass_n) read = PFXImportCertStore(&blob, with = NULL, PKCS12_ALWAYS_CNG_KSP | PKCS12_NO_PERSIST_KEY);
    if (!read) return GetLastError() == ERROR_INVALID_PASSWORD ? 1 : 2;

    int result = 4;
    PCCERT_CONTEXT one = CertFindCertificateInStore(read, X509_ASN_ENCODING, 0, CERT_FIND_HAS_PRIVATE_KEY, NULL, NULL), old = NULL;
    HCERTSTORE store = own_store();
    BYTE hash[20];
    DWORD size = sizeof hash;
    if (!one) result = 3;
    else if (store && print_n == 40 && CertGetCertificateContextProperty(one, CERT_SHA1_HASH_PROP_ID, hash, &size)) {
        for (int i = 0; i < 40; i++) print[i] = "0123456789ABCDEF"[i % 2 ? hash[i / 2] & 15 : hash[i / 2] >> 4];
        old = CertFindCertificateInStore(store, X509_ASN_ENCODING, 0, CERT_FIND_EXISTING, one, NULL);
        if (old && has_saved_key(old)) result = 0;
        else {
            HCERTSTORE kept = PFXImportCertStore(&blob, with, PKCS12_ALWAYS_CNG_KSP | CRYPT_USER_KEYSET);
            if (kept) {
                result = 0;
                for (PCCERT_CONTEXT c = NULL; (c = CertEnumCertificatesInStore(kept, c));)
                    if (!CertAddCertificateContextToStore(store, c, CERT_STORE_ADD_REPLACE_EXISTING, NULL)) { delete_key(c); result = 4; }
                CertCloseStore(kept, 0);
            }
        }
    }
    if (old) CertFreeCertificateContext(old);
    if (one) CertFreeCertificateContext(one);
    if (store) CertCloseStore(store, 0);
    CertCloseStore(read, 0);
    SecureZeroMemory(word, sizeof word);
    return result;
}

void transfuse_keys_clear(void) {
    HCERTSTORE store = own_store();
    if (!store) return;
    for (PCCERT_CONTEXT c; (c = CertEnumCertificatesInStore(store, NULL));) {
        delete_key(c);
        // This frees it too.
        if (!CertDeleteCertificateFromStore(c)) break;
    }
    CertCloseStore(store, 0);
}
#else
int transfuse_keys_load(const unsigned char *path, size_t n, const unsigned char *pass, size_t pass_n, unsigned char *print, size_t print_n) { return 4; }
void transfuse_keys_clear(void) {}
void transfuse_window_console(void) {}
// See Picker.ask_theme in src/pick.blood.
bool transfuse_window_light(void) { return false; }
#endif
