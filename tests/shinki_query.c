/* Load the actual library in a fresh process; never open a game. */
#include "shinki_emu.h"
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

static int text_is(ShinkiEmuBytes value, const char *expected) {
    return value.data && value.len == strlen(expected) && !memcmp(value.data, expected, value.len);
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
    if (api->describe(&descriptor, NULL) != ShinkiEmuOK ||
        !text_is(descriptor.plugin_id, "whitealbum2-Android") || !text_is(descriptor.family_id, "leaf")) return 7;
    if (query(ShinkiEmuABI_VERSION + 1, &api) != ShinkiEmuUNSUPPORTED || api ||
        query(ShinkiEmuABI_VERSION, NULL) != ShinkiEmuINVALID_ARGUMENT) return 8;
    puts("PASS native ABI v3 and descriptor (no game opened)");
    return 0;
}
