#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stddef.h>
#include <stdint.h>

typedef uint32_t OM_uint32;
typedef void *gss_ctx_id_t;
typedef void *gss_cred_id_t;
typedef void *gss_name_t;

typedef struct gss_OID_desc_struct {
    OM_uint32 length;
    void *elements;
} gss_OID_desc, *gss_OID;

typedef struct gss_OID_set_desc_struct {
    size_t count;
    gss_OID elements;
} gss_OID_set_desc, *gss_OID_set;

typedef struct gss_buffer_desc_struct {
    size_t length;
    void *value;
} gss_buffer_desc, *gss_buffer_t;

typedef struct gss_channel_bindings_struct *gss_channel_bindings_t;

static const OM_uint32 kGssFailure = 0x000D0000U;
static const OM_uint32 kGssComplete = 0U;

static unsigned char g_hostbased_oid_bytes[] = {0x2a, 0x86, 0x48, 0x86, 0xf7, 0x12, 0x01, 0x02, 0x01, 0x04};
static gss_OID_desc g_hostbased_oid_desc = {sizeof(g_hostbased_oid_bytes), g_hostbased_oid_bytes};
gss_OID GSS_C_NT_HOSTBASED_SERVICE = &g_hostbased_oid_desc;

static pthread_once_t g_once = PTHREAD_ONCE_INIT;
static void *g_lib = NULL;
static gss_OID *real_hostbased_oid = NULL;

static OM_uint32 (*real_acquire_cred)(OM_uint32 *, const gss_name_t, OM_uint32, const gss_OID_set, int,
                                      gss_cred_id_t *, gss_OID_set *, OM_uint32 *) = NULL;
static OM_uint32 (*real_delete_sec_context)(OM_uint32 *, gss_ctx_id_t *, gss_buffer_t) = NULL;
static OM_uint32 (*real_display_status)(OM_uint32 *, OM_uint32, int, const gss_OID, OM_uint32 *, gss_buffer_t) = NULL;
static OM_uint32 (*real_import_name)(OM_uint32 *, const gss_buffer_t, const gss_OID, gss_name_t *) = NULL;
static OM_uint32 (*real_init_sec_context)(OM_uint32 *, const gss_cred_id_t, gss_ctx_id_t *, const gss_name_t,
                                          const gss_OID, OM_uint32, OM_uint32, const gss_channel_bindings_t,
                                          const gss_buffer_t, gss_OID *, gss_buffer_t, OM_uint32 *, OM_uint32 *) = NULL;
static OM_uint32 (*real_release_buffer)(OM_uint32 *, gss_buffer_t) = NULL;
static OM_uint32 (*real_release_cred)(OM_uint32 *, gss_cred_id_t *) = NULL;
static OM_uint32 (*real_release_name)(OM_uint32 *, gss_name_t *) = NULL;

static void gss_init(void) {
    static const char *const paths[] = {
#if defined(__aarch64__)
        "/usr/lib/aarch64-linux-gnu/libgssapi_krb5.so.2",
        "/lib/aarch64-linux-gnu/libgssapi_krb5.so.2",
#elif defined(__x86_64__)
        "/usr/lib/x86_64-linux-gnu/libgssapi_krb5.so.2",
        "/lib/x86_64-linux-gnu/libgssapi_krb5.so.2",
#endif
        "/usr/lib64/libgssapi_krb5.so.2",
        "/lib64/libgssapi_krb5.so.2",
        "/usr/lib/libgssapi_krb5.so.2"
    };
    for (size_t i = 0; i < sizeof(paths) / sizeof(paths[0]); ++i) {
        g_lib = dlopen(paths[i], RTLD_LAZY | RTLD_LOCAL);
        if (!g_lib) continue;
        real_hostbased_oid = (gss_OID *)dlsym(g_lib, "GSS_C_NT_HOSTBASED_SERVICE");
        real_acquire_cred = dlsym(g_lib, "gss_acquire_cred");
        real_delete_sec_context = dlsym(g_lib, "gss_delete_sec_context");
        real_display_status = dlsym(g_lib, "gss_display_status");
        real_import_name = dlsym(g_lib, "gss_import_name");
        real_init_sec_context = dlsym(g_lib, "gss_init_sec_context");
        real_release_buffer = dlsym(g_lib, "gss_release_buffer");
        real_release_cred = dlsym(g_lib, "gss_release_cred");
        real_release_name = dlsym(g_lib, "gss_release_name");
        if (real_acquire_cred && real_delete_sec_context && real_display_status && real_import_name
            && real_init_sec_context && real_release_buffer && real_release_cred && real_release_name) {
            return;
        }
        dlclose(g_lib);
        g_lib = NULL;
    }
}

static gss_OID translate_oid(const gss_OID oid) {
    if (oid == &g_hostbased_oid_desc && real_hostbased_oid && *real_hostbased_oid) return *real_hostbased_oid;
    return oid;
}

OM_uint32 gss_acquire_cred(OM_uint32 *minor_status, const gss_name_t desired_name, OM_uint32 time_req,
                           const gss_OID_set desired_mechs, int cred_usage, gss_cred_id_t *output_cred_handle,
                           gss_OID_set *actual_mechs, OM_uint32 *time_rec) {
    pthread_once(&g_once, gss_init);
    if (!real_acquire_cred) {
        if (minor_status) *minor_status = 0;
        return kGssFailure;
    }
    return real_acquire_cred(minor_status, desired_name, time_req, desired_mechs, cred_usage,
                             output_cred_handle, actual_mechs, time_rec);
}

OM_uint32 gss_delete_sec_context(OM_uint32 *minor_status, gss_ctx_id_t *context_handle, gss_buffer_t output_token) {
    pthread_once(&g_once, gss_init);
    if (!real_delete_sec_context) {
        if (minor_status) *minor_status = 0;
        return kGssComplete;
    }
    return real_delete_sec_context(minor_status, context_handle, output_token);
}

OM_uint32 gss_display_status(OM_uint32 *minor_status, OM_uint32 status_value, int status_type,
                             const gss_OID mech_type, OM_uint32 *message_context, gss_buffer_t status_string) {
    pthread_once(&g_once, gss_init);
    if (!real_display_status) {
        if (minor_status) *minor_status = 0;
        if (status_string) {
            status_string->length = 0;
            status_string->value = NULL;
        }
        return kGssFailure;
    }
    return real_display_status(minor_status, status_value, status_type, translate_oid(mech_type),
                               message_context, status_string);
}

OM_uint32 gss_import_name(OM_uint32 *minor_status, const gss_buffer_t input_name_buffer,
                          const gss_OID input_name_type, gss_name_t *output_name) {
    pthread_once(&g_once, gss_init);
    if (!real_import_name) {
        if (minor_status) *minor_status = 0;
        return kGssFailure;
    }
    return real_import_name(minor_status, input_name_buffer, translate_oid(input_name_type), output_name);
}

OM_uint32 gss_init_sec_context(OM_uint32 *minor_status, const gss_cred_id_t claimant_cred_handle,
                               gss_ctx_id_t *context_handle, const gss_name_t target_name, const gss_OID mech_type,
                               OM_uint32 req_flags, OM_uint32 time_req, const gss_channel_bindings_t input_chan_bindings,
                               const gss_buffer_t input_token, gss_OID *actual_mech_type, gss_buffer_t output_token,
                               OM_uint32 *ret_flags, OM_uint32 *time_rec) {
    pthread_once(&g_once, gss_init);
    if (!real_init_sec_context) {
        if (minor_status) *minor_status = 0;
        return kGssFailure;
    }
    return real_init_sec_context(minor_status, claimant_cred_handle, context_handle, target_name,
                                 translate_oid(mech_type), req_flags, time_req, input_chan_bindings,
                                 input_token, actual_mech_type, output_token, ret_flags, time_rec);
}

OM_uint32 gss_release_buffer(OM_uint32 *minor_status, gss_buffer_t buffer) {
    pthread_once(&g_once, gss_init);
    if (!real_release_buffer) {
        if (minor_status) *minor_status = 0;
        return kGssComplete;
    }
    return real_release_buffer(minor_status, buffer);
}

OM_uint32 gss_release_cred(OM_uint32 *minor_status, gss_cred_id_t *cred_handle) {
    pthread_once(&g_once, gss_init);
    if (!real_release_cred) {
        if (minor_status) *minor_status = 0;
        return kGssComplete;
    }
    return real_release_cred(minor_status, cred_handle);
}

OM_uint32 gss_release_name(OM_uint32 *minor_status, gss_name_t *input_name) {
    pthread_once(&g_once, gss_init);
    if (!real_release_name) {
        if (minor_status) *minor_status = 0;
        return kGssComplete;
    }
    return real_release_name(minor_status, input_name);
}
