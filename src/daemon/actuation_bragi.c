#include "actuation_bragi.h"
#include "usb.h"
#include "bragi_proto.h"
#include "bragi_common.h"

// Table headers and record sizes of the volatile magnetic switch resources
#define ACTUATION_TABLE_ID      0x30
#define ACTUATION_RECORD_LEN    3   // key_id, enabled, actuation
#define RT_TABLE_ID             0x36
#define RT_RECORD_LEN           5   // key_id, flags, actuation, press, release
#define TABLE_HEADER_LEN        3   // table_id, 0x00, record count
#define MAGNETIC_KEY_COUNT      68

// Bragi key IDs that have magnetic switches. ESC (0x29) is not one of them.
static int is_magnetic_key(int key_id){
    return (key_id >= 0x04 && key_id <= 0x28) || (key_id >= 0x2a && key_id <= 0x39)
        || key_id == 0x64 || key_id == 0x65
        || (key_id >= 0x69 && key_id <= 0x6f) || (key_id >= 0x73 && key_id <= 0x77)
        || key_id == 0x7a;
}

void cmd_actuation_bragi(usbdevice* kb, usbmode* mode, int dummy, int keyindex, const char* parameter){
    (void)kb;
    (void)dummy;

    if(keyindex == -1 && parameter && !strcmp(parameter, "clear")){
        // Back to the unconfigured defaults. Nothing is sent until a key is set again,
        // so the device keeps its current settings.
        memset(&mode->actuation, 0, sizeof(mode->actuation));
        memset(mode->actuation.actuation, ACTUATION_DEFAULT, sizeof(mode->actuation.actuation));
        memset(mode->actuation.rt_press, RT_SENSITIVITY_MIN, sizeof(mode->actuation.rt_press));
        memset(mode->actuation.rt_release, RT_SENSITIVITY_MIN, sizeof(mode->actuation.rt_release));
        return;
    }

    if(!is_magnetic_key(keyindex))
        return;

    uint tenths;
    char extra;
    if(sscanf(parameter, "%u%c", &tenths, &extra) != 1 || tenths < ACTUATION_MIN || tenths > ACTUATION_MAX)
        return;

    mode->actuation.actuation[keyindex] = tenths;
    mode->actuation.actuation_set[keyindex] = 1;
    mode->actuation.configured = 1;
    mode->actuation.forceupdate = 1;
}

// Parses a sensitivity at the start of str. Returns the text after it, or NULL if invalid.
static const char* parse_rt_sensitivity(const char* str, uchar* out){
    uint tenths;
    int consumed = 0;
    if(!isdigit((uchar)*str) || sscanf(str, "%u%n", &tenths, &consumed) != 1
            || tenths < RT_SENSITIVITY_MIN || tenths > RT_SENSITIVITY_MAX)
        return NULL;
    *out = tenths;
    return str + consumed;
}

void cmd_rapidtrigger_bragi(usbdevice* kb, usbmode* mode, int dummy, int keyindex, const char* parameter){
    (void)kb;
    (void)dummy;

    if(!is_magnetic_key(keyindex))
        return;

    char modestr[16];
    int consumed = 0;
    if(sscanf(parameter, "%15[a-z]%n", modestr, &consumed) != 1)
        return;

    uchar rt_mode;
    if(!strcmp(modestr, "off"))
        rt_mode = RT_MODE_OFF;
    else if(!strcmp(modestr, "on") || !strcmp(modestr, "standard"))
        rt_mode = RT_MODE_STANDARD;
    else if(!strcmp(modestr, "continuous"))
        rt_mode = RT_MODE_CONTINUOUS;
    else
        return;

    // Press and release sensitivities are optional and keep their current values when omitted
    uchar press = mode->actuation.rt_press[keyindex];
    uchar release = mode->actuation.rt_release[keyindex];
    const char* rest = parameter + consumed;
    if(*rest == ','){
        if(!(rest = parse_rt_sensitivity(rest + 1, &press)))
            return;
        if(*rest == ',' && !(rest = parse_rt_sensitivity(rest + 1, &release)))
            return;
    }
    if(*rest)
        return;

    mode->actuation.rt_mode[keyindex] = rt_mode;
    mode->actuation.rt_press[keyindex] = press;
    mode->actuation.rt_release[keyindex] = release;
    mode->actuation.rt_set[keyindex] = 1;
    mode->actuation.configured = 1;
    mode->actuation.forceupdate = 1;
}

typedef enum {
    RES_READ_OK,        // Read len > 0 bytes
    RES_READ_EMPTY,     // Opened cleanly but holds no data, as write-only resources do
    RES_READ_ERROR,     // Could not be opened or read
} res_read_status;

// Reads a resource through the generic handle. On RES_READ_OK, the caller must free *data.
static res_read_status read_resource(usbdevice* kb, ushort resource, uchar** data, uint32_t* len){
    *data = NULL;
    *len = 0;
    if(bragi_open_handle(kb, BRAGI_GENERIC_HANDLE, resource))
        return RES_READ_ERROR;
    int err = bragi_read_from_handle_checked(kb, BRAGI_GENERIC_HANDLE, data, len);
    bragi_close_handle(kb, BRAGI_GENERIC_HANDLE);
    if(err)
        return RES_READ_ERROR;
    return *len ? RES_READ_OK : RES_READ_EMPTY;
}

// Writes a whole resource through the generic handle, failing on any device error
static int write_resource(usbdevice* kb, ushort resource, const uchar* data, uint32_t len){
    const int ckb_id = INDEX_OF(kb, keyboard);
    size_t buf_len = bragi_calculate_buffer_size(kb, len);
    if(buf_len < BRAGI_JUMBO_SIZE)
        buf_len = BRAGI_JUMBO_SIZE;
    uchar* pkt = calloc(1, buf_len);
    if(!pkt){
        ckb_err("ckb%d: Failed to allocate %zu bytes for resource 0x%04hx", ckb_id, buf_len, resource);
        return 1;
    }
    // The payload goes after the 7 byte write header
    memcpy(pkt + 7, data, len);

    int ret = 1;
    int open = bragi_open_handle(kb, BRAGI_GENERIC_HANDLE, resource);
    if(!open){
        ret = bragi_write_to_handle_checked(kb, pkt, BRAGI_GENERIC_HANDLE, buf_len, len);
        bragi_close_handle(kb, BRAGI_GENERIC_HANDLE);
    }
    if(ret)
        ckb_err("ckb%d: Failed to write resource 0x%04hx", ckb_id, resource);
    free(pkt);
    return ret;
}

// Returns the record count if data holds a well-formed table, or 0 otherwise
static uint table_records(const uchar* data, uint32_t len, uchar table_id, uint record_len){
    if(len < TABLE_HEADER_LEN || data[0] != table_id || data[1] != 0x00)
        return 0;
    uint count = data[2];
    if(count < 1 || count > ACTUATION_KEYS || len < TABLE_HEADER_LEN + (size_t)count * record_len)
        return 0;
    return count;
}

static int any_key_set(const uchar* set){
    for(int i = 0; i < ACTUATION_KEYS; i++)
        if(set[i])
            return 1;
    return 0;
}

static int write_actuation_table(usbdevice* kb, const actuationset* act){
    if(!any_key_set(act->actuation_set))
        return 0;

    uchar* data;
    uint32_t len;
    res_read_status status = read_resource(kb, BRAGI_RES_ACTUATION, &data, &len);
    if(status == RES_READ_ERROR){
        ckb_err("ckb%d: Could not read the actuation table, not writing it", INDEX_OF(kb, keyboard));
        return 1;
    }
    if(status == RES_READ_EMPTY){
        // Write-only resource: build the full table, with the default actuation for keys that weren't set
        len = TABLE_HEADER_LEN + MAGNETIC_KEY_COUNT * ACTUATION_RECORD_LEN;
        data = calloc(1, len);
        if(!data)
            return 1;
        data[0] = ACTUATION_TABLE_ID;
        data[2] = MAGNETIC_KEY_COUNT;
        uchar* rec = data + TABLE_HEADER_LEN;
        for(int key_id = 0; key_id < ACTUATION_KEYS; key_id++){
            if(!is_magnetic_key(key_id))
                continue;
            rec[0] = key_id;
            rec[1] = 1;
            rec[2] = ACTUATION_DEFAULT;
            rec += ACTUATION_RECORD_LEN;
        }
    }

    uint count = table_records(data, len, ACTUATION_TABLE_ID, ACTUATION_RECORD_LEN);
    if(!count){
        ckb_warn("ckb%d: Unexpected actuation table (%" PRIu32 " bytes), not writing it", INDEX_OF(kb, keyboard), len);
        free(data);
        return 1;
    }

    // Patch the keys that were set in place, keeping order, length and all other records intact
    for(uint i = 0; i < count; i++){
        uchar* rec = data + TABLE_HEADER_LEN + i * ACTUATION_RECORD_LEN;
        if(!is_magnetic_key(rec[0]) || !act->actuation_set[rec[0]])
            continue;
        rec[1] = 1;
        rec[2] = act->actuation[rec[0]];
    }

    int ret = write_resource(kb, BRAGI_RES_ACTUATION, data, len);
    free(data);
    return ret;
}

static int write_rapid_trigger_table(usbdevice* kb, const actuationset* act){
    // This table also carries the actuation point, so it needs updating for either setting
    if(!any_key_set(act->rt_set) && !any_key_set(act->actuation_set))
        return 0;

    uchar* data;
    uint32_t len;
    read_resource(kb, BRAGI_RES_RAPID_TRIGGER, &data, &len);
    // The record layout and trailing padding of this table are not fully known,
    // so only ever patch what the device gave us rather than guessing a table.
    uint count = table_records(data, len, RT_TABLE_ID, RT_RECORD_LEN);
    if(!count){
        ckb_warn("ckb%d: Could not read a valid Rapid Trigger table (%" PRIu32 " bytes), not writing it", INDEX_OF(kb, keyboard), len);
        free(data);
        return 1;
    }

    // Only patch the fields that were set, leaving everything else as the device reported it
    for(uint i = 0; i < count; i++){
        uchar* rec = data + TABLE_HEADER_LEN + i * RT_RECORD_LEN;
        const uchar key_id = rec[0];
        if(!is_magnetic_key(key_id))
            continue;
        if(act->rt_set[key_id]){
            rec[1] = act->rt_mode[key_id];
            rec[3] = act->rt_press[key_id];
            rec[4] = act->rt_release[key_id];
        }
        if(act->actuation_set[key_id])
            rec[2] = act->actuation[key_id];
    }

    int ret = write_resource(kb, BRAGI_RES_RAPID_TRIGGER, data, len);
    free(data);
    return ret;
}

#define FIELD_CHANGED(field)    memcmp(lastact->field, newact->field, sizeof(newact->field))
#define FIELD_COPY(field)       memcpy(lastact->field, newact->field, sizeof(newact->field))

int updateactuation_bragi(usbdevice* kb, int force){
    if(!kb->active || !HAS_FEATURES(kb, FEAT_ACTUATION) || !kb->profile)
        return 0;
    actuationset* lastact = &kb->profile->lastactuation;
    actuationset* newact = &kb->profile->currentmode->actuation;
    if(!newact->configured)
        return 0;

    // Settings only change through commands, which request an update. Without one, nothing is sent,
    // so a write the device rejected is retried on the next command rather than on every RGB frame.
    const int resend = force || lastact->forceupdate;
    if(!resend && !newact->forceupdate)
        return 0;

    const int actuation_changed = FIELD_CHANGED(actuation) || FIELD_CHANGED(actuation_set);
    // The Rapid Trigger table carries the actuation point as well
    const int rt_changed = actuation_changed || FIELD_CHANGED(rt_mode) || FIELD_CHANGED(rt_press)
            || FIELD_CHANGED(rt_release) || FIELD_CHANGED(rt_set);

    // Only remember what the device accepted, so failed halves are sent again next time
    int ret = 0;
    if(resend || actuation_changed){
        if(write_actuation_table(kb, newact)){
            ret = 1;
        } else {
            FIELD_COPY(actuation);
            FIELD_COPY(actuation_set);
        }
    }
    if(resend || rt_changed){
        if(write_rapid_trigger_table(kb, newact)){
            ret = 1;
        } else {
            FIELD_COPY(rt_mode);
            FIELD_COPY(rt_press);
            FIELD_COPY(rt_release);
            FIELD_COPY(rt_set);
        }
    }

    lastact->forceupdate = newact->forceupdate = 0;
    return ret;
}
