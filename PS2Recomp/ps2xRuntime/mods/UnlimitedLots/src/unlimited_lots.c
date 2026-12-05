/*
 * Unlimited Lots: removes the lot object limit ("fire code") in buy and build mode.
 *
 * Function 0x15B228 works out how full the lot is: it adds up every object's cost (polygons,
 * textures, memory) and stores the fill ratio in the lot-capacity struct it gets in a0 (a global at
 * 0x51FF74): +0x8 clamped to 1.0, +0xC unclamped. Buy and build mode refuse new objects once the ratio
 * reaches 1.0, and the fire-code warnings come at 0.8, 0.9, 0.97 and 1.0. This mod hooks the function
 * and sets both ratios to 0 after each run, so every check sees an empty lot (the meter shows empty).
 *
 * The game still has the PS2's 32 MB, so a very full lot can run it out of memory: save first.
 *
 * Needs a game with mod API version 2 (api->hook_function).
 * Build:  mods\_sdk\build_mod.bat mods\UnlimitedLots   (close the game first)
 */
#include "s2r_mod_api.h"

#include <stdlib.h>
#include <string.h>

#define LOT_METER_FUNCTION 0x0015B228u

static const S2RModApi *api;
static int unlimited = 1;        /* "unlimited" in mod.ini, the checkbox in F2 */
static volatile int active = 1;  /* what the hook (game thread) reads */
static int hooked = 0;

/* Game thread: right after the lot meter has been worked out. */
static void after_lot_meter(S2RHookCall *call, void *user)
{
    (void)user;
    if (!active)
        return;
    uint32_t meter = call->args[0] & 0x01FFFFFFu;
    if (meter == 0u || meter + 0x10u > api->ram_size)
        return;
    memset(api->ram + meter + 0x8u, 0, 8); /* +0x8 ratio, +0xC unclamped ratio: 0.0f */
}

/* The code this mod expects at the addresses it relies on (SLES-53718). */
static int game_matches(void)
{
    static const struct { uint32_t address, value; } expected[] = {
        {0x0015B228u, 0x27BDFFC0u}, /* addiu sp, sp, -0x40   (lot meter function) */
        {0x0015B404u, 0xE6000008u}, /* swc1 f0, 0x8(s0)      (ratio)              */
        {0x0015B40Cu, 0xE600000Cu}, /* swc1 f0, 0xC(s0)      (unclamped ratio)    */
        {0x002E7E00u, 0x46010036u}, /* c.le.s f0, f1         (placement check)    */
    };
    for (size_t i = 0; i < sizeof(expected) / sizeof(expected[0]); ++i)
    {
        uint32_t value = 0;
        if (!api->read(expected[i].address, &value, sizeof(value)) || value != expected[i].value)
        {
            api->log("game code not recognised at 0x%08X: not the PAL game (SLES-53718)?", expected[i].address);
            return 0;
        }
    }
    return 1;
}

S2R_EXPORT int S2R_ModInit(const S2RModApi *modApi)
{
    api = modApi;
    if (api->version < 2 || api->size < offsetof(S2RModApi, hook_function) + sizeof(api->hook_function))
    {
        api->log("needs a newer S2Recomp (mod API version 2), turned off");
        return 1;
    }
    if (!game_matches())
        return 1;

    unlimited = atoi(api->ini_get("unlimited", "1")) != 0;
    active = unlimited;
    hooked = api->hook_function(LOT_METER_FUNCTION, NULL, after_lot_meter, NULL);
    if (!hooked)
    {
        api->log("cannot hook the lot meter at 0x%08X, turned off", LOT_METER_FUNCTION);
        return 1;
    }
    api->log("lot object limit %s", unlimited ? "removed" : "kept (unlimited = 0)");
    return 0;
}

S2R_EXPORT void S2R_ModMenu(const S2RUi *ui)
{
    if (ui->checkbox("No lot object limit", &unlimited))
    {
        active = unlimited;
        api->ini_set("unlimited", unlimited ? "1" : "0");
        api->notify(unlimited ? "Lot object limit off" : "Lot object limit on");
    }
    ui->text_disabled("Off: the fire-code limit and its warnings come back.");
    ui->text_disabled("The game still has 32 MB: a very full lot can crash it. Save first.");
}
