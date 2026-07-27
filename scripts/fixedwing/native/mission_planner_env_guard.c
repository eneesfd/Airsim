#define _GNU_SOURCE

#include <dlfcn.h>
#include <errno.h>
#include <pthread.h>
#include <stddef.h>
#include <string.h>

typedef int (*setenv_function)(const char *, const char *, int);

static pthread_once_t setenv_resolution_once = PTHREAD_ONCE_INIT;
static setenv_function real_setenv = NULL;

static void initialize_real_setenv(void)
{
    real_setenv = (setenv_function)dlsym(RTLD_NEXT, "setenv");
}

static setenv_function resolve_setenv(void)
{
    int result = pthread_once(
        &setenv_resolution_once,
        initialize_real_setenv);
    if (result != 0) {
        errno = result;
        return NULL;
    }
    return real_setenv;
}

static int is_mission_planner_gstreamer_override(
    const char *name,
    const char *value)
{
    static const char broken_path_prefix[] =
        "/usr/lib/bin;/usr/lib/lib;";

    if (name == NULL || value == NULL) {
        return 0;
    }
    if (strcmp(name, "GST_PLUGIN_PATH") == 0
        && strcmp(value, "/usr/lib/lib") == 0) {
        return 1;
    }
    if (strcmp(name, "PATH") == 0
        && strncmp(
               value,
               broken_path_prefix,
               sizeof(broken_path_prefix) - 1)
            == 0) {
        return 1;
    }
    return 0;
}

int setenv(const char *name, const char *value, int overwrite)
{
    setenv_function real_setenv = resolve_setenv();

    /*
     * Mission Planner's Linux GStreamer discovery treats a shared-library
     * directory as an SDK root. It consequently replaces GST_PLUGIN_PATH
     * with /usr/lib/lib and PATH with a semicolon-delimited Windows value.
     * Preserve the validated user-local GStreamer environment for only those
     * two exact upstream assignments.
     */
    if (is_mission_planner_gstreamer_override(name, value)) {
        return 0;
    }
    if (real_setenv == NULL) {
        errno = ENOSYS;
        return -1;
    }
    return real_setenv(name, value, overwrite);
}
