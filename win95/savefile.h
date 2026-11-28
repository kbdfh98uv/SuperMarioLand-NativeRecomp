#ifndef SML_SAVEFILE_H
#define SML_SAVEFILE_H
/* Transaction policy shared by the Win32 frontend and failure-injection tests.
 * A valid file here means the expected byte length, not a verified game checksum. */
#include <stdbool.h>
typedef enum { SAVE_ABSENT, SAVE_VALID, SAVE_INVALID, SAVE_ERROR } SaveStatus;
typedef enum { SAVE_MAIN, SAVE_BACKUP, SAVE_TEMP } SaveSlot;
typedef struct {
    SaveStatus (*status)(SaveSlot);
    bool (*write_temp)(void); /* must finish and flush before returning true */
    bool (*remove)(SaveSlot);
    bool (*move)(SaveSlot, SaveSlot);
} SaveOps;

static inline bool save_commit(const SaveOps *ops) {
    if (!ops->write_temp()) return false;
    SaveStatus main = ops->status(SAVE_MAIN);
    bool rotated = false;
    if (main == SAVE_ERROR) goto fail;
    if (main == SAVE_VALID) {
        SaveStatus backup = ops->status(SAVE_BACKUP);
        if (backup == SAVE_ERROR) goto fail;
        if (backup != SAVE_ABSENT && !ops->remove(SAVE_BACKUP)) goto fail;
        if (!ops->move(SAVE_MAIN, SAVE_BACKUP)) goto fail;
        rotated = true;
    } else if (main == SAVE_INVALID) {
        /* Never rotate a truncated main over a potentially good backup. */
        if (!ops->remove(SAVE_MAIN)) goto fail;
    }
    if (!ops->move(SAVE_TEMP, SAVE_MAIN)) {
        if (rotated) ops->move(SAVE_BACKUP, SAVE_MAIN);
        goto fail;
    }
    return true;
fail:
    ops->remove(SAVE_TEMP);
    return false;
}
#endif
