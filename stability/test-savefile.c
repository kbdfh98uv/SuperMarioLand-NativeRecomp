#include <assert.h>
#include <stdio.h>
#include "savefile.h"

/* Synthetic file state and contents; no game data or platform dependency. */
static SaveStatus slots[3];
static int values[3], fail_write, fail_remove, fail_move_from, fail_publish, fail_restore;
static SaveStatus status(SaveSlot s) { return slots[s]; }
static bool write_temp(void) {
    if (fail_write) return false;
    slots[SAVE_TEMP] = SAVE_VALID; values[SAVE_TEMP] = 99; return true;
}
static bool remove_slot(SaveSlot s) {
    if (fail_remove == (int)s) return false;
    slots[s] = SAVE_ABSENT; return true;
}
static bool move_slot(SaveSlot from, SaveSlot to) {
    if (fail_move_from == (int)from || (fail_publish && from == SAVE_TEMP) ||
        (fail_restore && from == SAVE_BACKUP)) return false;
    assert(slots[from] != SAVE_ABSENT && slots[to] == SAVE_ABSENT);
    slots[to] = slots[from]; values[to] = values[from]; slots[from] = SAVE_ABSENT;
    return true;
}
static const SaveOps ops = {status, write_temp, remove_slot, move_slot};
static void init(SaveStatus main, SaveStatus backup) {
    slots[SAVE_MAIN] = main; slots[SAVE_BACKUP] = backup; slots[SAVE_TEMP] = SAVE_ABSENT;
    values[SAVE_MAIN] = 11; values[SAVE_BACKUP] = 22;
    fail_write = fail_publish = fail_restore = 0; fail_remove = fail_move_from = -1;
}
int main(void) {
    init(SAVE_ABSENT, SAVE_ABSENT); assert(save_commit(&ops));
    assert(values[SAVE_MAIN] == 99 && slots[SAVE_BACKUP] == SAVE_ABSENT);
    init(SAVE_VALID, SAVE_VALID); assert(save_commit(&ops));
    assert(values[SAVE_MAIN] == 99 && values[SAVE_BACKUP] == 11);
    init(SAVE_INVALID, SAVE_VALID); assert(save_commit(&ops));
    assert(values[SAVE_MAIN] == 99 && values[SAVE_BACKUP] == 22);
    init(SAVE_ABSENT, SAVE_VALID); assert(save_commit(&ops));
    assert(values[SAVE_MAIN] == 99 && values[SAVE_BACKUP] == 22);
    init(SAVE_VALID, SAVE_VALID); fail_write = 1; assert(!save_commit(&ops));
    assert(values[SAVE_MAIN] == 11 && values[SAVE_BACKUP] == 22);
    init(SAVE_VALID, SAVE_VALID); fail_remove = SAVE_BACKUP; assert(!save_commit(&ops));
    assert(slots[SAVE_MAIN] == SAVE_VALID && values[SAVE_MAIN] == 11);
    init(SAVE_VALID, SAVE_VALID); fail_move_from = SAVE_MAIN; assert(!save_commit(&ops));
    assert(slots[SAVE_MAIN] == SAVE_VALID && values[SAVE_MAIN] == 11);
    init(SAVE_VALID, SAVE_VALID); fail_publish = 1; assert(!save_commit(&ops));
    assert(slots[SAVE_MAIN] == SAVE_VALID && values[SAVE_MAIN] == 11);
    init(SAVE_VALID, SAVE_VALID); fail_publish = fail_restore = 1; assert(!save_commit(&ops));
    assert(slots[SAVE_MAIN] == SAVE_ABSENT && slots[SAVE_BACKUP] == SAVE_VALID && values[SAVE_BACKUP] == 11);
    init(SAVE_INVALID, SAVE_VALID); fail_publish = 1; assert(!save_commit(&ops));
    assert(slots[SAVE_BACKUP] == SAVE_VALID && values[SAVE_BACKUP] == 22);
    init(SAVE_ERROR, SAVE_VALID); assert(!save_commit(&ops));
    assert(slots[SAVE_BACKUP] == SAVE_VALID && values[SAVE_BACKUP] == 22);
    init(SAVE_VALID, SAVE_ERROR); assert(!save_commit(&ops));
    assert(slots[SAVE_MAIN] == SAVE_VALID && values[SAVE_MAIN] == 11);
    puts("Save transaction: 12 scenarios passed");
}
