/* Load the actual library in a fresh process; never open a game. */
#include "shinki_emu.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

static ShinkiEmuBytes text(const char *value) {
    ShinkiEmuBytes bytes = {(const uint8_t *)value, strlen(value)};
    return bytes;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **argv) {
    if (argc < 2) return 2;
    for (int i = 2; i < argc; ++i) {
        if (!AddDllDirectory(argv[i])) {
            fprintf(stderr, "AddDllDirectory failed: %lu\n", GetLastError());
            return 3;
        }
    }
    HMODULE library = LoadLibraryExW(argv[1], NULL,
        LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS);
    if (!library) {
        fprintf(stderr, "LoadLibraryExW failed: %lu\n", GetLastError());
        return 4;
    }
    ShinkiEmuQuery query = (ShinkiEmuQuery)GetProcAddress(library, "shinki_emu_query");
#else
int main(int argc, char **argv) {
    if (argc != 2) return 2;
    void *library = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!library) {
        fprintf(stderr, "dlopen failed: %s\n", dlerror());
        return 4;
    }
    ShinkiEmuQuery query = (ShinkiEmuQuery)dlsym(library, "shinki_emu_query");
#endif
    if (!query) return 5;
    const ShinkiEmuCoreApi *api = NULL;
    if (query(ShinkiEmuABI_VERSION, &api) != ShinkiEmuOK || !api ||
        api->header.size != sizeof(*api) || api->header.version != ShinkiEmuABI_VERSION ||
        !api->initialize || !api->describe || !api->probe || !api->open || !api->input ||
        !api->control || !api->state || !api->frame || !api->cancel || !api->close || !api->extension) return 6;
    ShinkiEmuDescriptor descriptor = {0};
    if (api->describe(&descriptor, NULL) != ShinkiEmuOK) return 7;
    const void *extension = NULL;
    if (api->extension(text("shinki.emu.multi_core"), 1, &extension) != ShinkiEmuUNSUPPORTED || extension ||
        api->extension(text("shinki.emu.android_context"), 1, &extension) != ShinkiEmuUNSUPPORTED || extension) return 9;
    if (query(ShinkiEmuABI_VERSION + 1, &api) != ShinkiEmuUNSUPPORTED || api ||
        query(ShinkiEmuABI_VERSION, NULL) != ShinkiEmuINVALID_ARGUMENT) return 8;
    const ShinkiEmuBytes fields[] = {descriptor.display_name, descriptor.plugin_id, descriptor.family_id};
    for (size_t i = 0; i < sizeof(fields) / sizeof(fields[0]); ++i) {
        if (!fields[i].data || fields[i].len > 256) return 7;
        printf("%.*s\n", (int)fields[i].len, (const char *)fields[i].data);
    }
    return 0;
}
