
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>
#include <cstdio>

#include <aml-psdk/game_sa/plugin.h>
#include <aml-psdk/game_sa/Events.h>
#include <aml-psdk/game_sa/entity/Ped.h>
#include <aml-psdk/game_sa/entity/Vehicle.h>
#include <aml-psdk/game_sa/other/Pools.h>
#include <aml-psdk/game_sa/engine/Sprite2d.h>
#include <aml-psdk/game_sa/engine/Font.h>

MYMODCFG(net.kays.npccontrol, Kays NPC Control, 1.2, Kays)

static const int MAX_FROZEN_PEDS = 128;
static const int MAX_FROZEN_VEHICLES = 128;

// =====================================================
// RECORDS
// =====================================================

struct FrozenPedRecord
{
    int ref;
    bool oldMove;
    bool oldTurn;
};

struct FrozenVehicleRecord
{
    int ref;
    bool oldMove;
    bool oldTurn;
};

static FrozenPedRecord g_FrozenPeds[MAX_FROZEN_PEDS];
static FrozenVehicleRecord g_FrozenVehicles[MAX_FROZEN_VEHICLES];

static int g_FrozenPedCount = 0;
static int g_FrozenVehicleCount = 0;

static int g_SelectedPedRef = -1;
static bool g_MenuOpen = false;

// =====================================================
// UI
// =====================================================

static const float BUTTON_X = 35.0f;
static const float BUTTON_Y = 120.0f;
static const float BUTTON_SIZE = 54.0f;

static const float MENU_X = BUTTON_X + 65.0f;
static const float MENU_Y = BUTTON_Y;
static const float MENU_W = 410.0f;
static const float MENU_H = 360.0f;

static const float ITEM_X = MENU_X + 15.0f;
static const float ITEM_W = 380.0f;
static const float ITEM_H = 43.0f;
static const float ITEM_GAP = 8.0f;

// =====================================================
// PLAYER
// =====================================================

static CPed* GetPlayer()
{
    typedef CPed* (*FindPlayerPed_t)(int);

    static FindPlayerPed_t FindPlayerPed =
        (FindPlayerPed_t)aml->GetSym(
            aml->GetLibHandle("libGTASA.so"),
            "_Z13FindPlayerPedi"
        );

    if (!FindPlayerPed)
        return nullptr;

    return FindPlayerPed(0);
}

// =====================================================
// FIND NPC
// =====================================================

static CPed* FindNearestNPC()
{
    CPed* player = GetPlayer();

    if (!player || !CPools::ms_pPedPool)
        return nullptr;

    CPed* nearest = nullptr;
    float nearestDistance = 999999.0f;

    CPedPool* pool = CPools::ms_pPedPool;

    for (int i = 0; i < pool->GetSize(); ++i)
    {
        CPed* ped = pool->GetAt(i);

        if (!ped || ped == player ||
            ped->IsPlayer() || !ped->IsAlive())
            continue;

        CVector a = player->GetPosition();
        CVector b = ped->GetPosition();

        float dx = a.x - b.x;
        float dy = a.y - b.y;
        float dz = a.z - b.z;

        float distance = dx * dx + dy * dy + dz * dz;

        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearest = ped;
        }
    }

    return nearest;
}

// =====================================================
// PED RECORD
// =====================================================

static int FindFrozenPed(int ref)
{
    for (int i = 0; i < g_FrozenPedCount; ++i)
        if (g_FrozenPeds[i].ref == ref)
            return i;

    return -1;
}

static bool AddFrozenPed(CPed* ped)
{
    if (!ped || !ped->IsAlive())
        return false;

    int ref = CPools::GetPedRef(ped);

    if (ref < 0)
        return false;

    if (FindFrozenPed(ref) >= 0)
        return true;

    if (g_FrozenPedCount >= MAX_FROZEN_PEDS)
        return false;

    FrozenPedRecord& record =
        g_FrozenPeds[g_FrozenPedCount++];

    record.ref = ref;
    record.oldMove = ped->bDisableMoveForce;
    record.oldTurn = ped->bDisableTurnForce;

    ped->bDisableMoveForce = true;
    ped->bDisableTurnForce = true;

    ped->m_vecMoveSpeed.x = 0.0f;
    ped->m_vecMoveSpeed.y = 0.0f;
    ped->m_vecMoveSpeed.z = 0.0f;

    ped->m_vecTurnSpeed.x = 0.0f;
    ped->m_vecTurnSpeed.y = 0.0f;
    ped->m_vecTurnSpeed.z = 0.0f;

    ped->ClearAimFlag();
    ped->StopNonPartialAnims();

    return true;
}

static void RemoveFrozenPed(int index)
{
    if (index < 0 || index >= g_FrozenPedCount)
        return;

    FrozenPedRecord record = g_FrozenPeds[index];
    CPed* ped = CPools::GetPed(record.ref);

    if (ped)
    {
        ped->bDisableMoveForce = record.oldMove;
        ped->bDisableTurnForce = record.oldTurn;

        ped->m_vecMoveSpeed.x = 0.0f;
        ped->m_vecMoveSpeed.y = 0.0f;
        ped->m_vecMoveSpeed.z = 0.0f;

        ped->m_vecTurnSpeed.x = 0.0f;
        ped->m_vecTurnSpeed.y = 0.0f;
        ped->m_vecTurnSpeed.z = 0.0f;

        ped->RestartNonPartialAnims();
    }

    for (int i = index; i < g_FrozenPedCount - 1; ++i)
        g_FrozenPeds[i] = g_FrozenPeds[i + 1];

    --g_FrozenPedCount;
}

// =====================================================
// VEHICLE RECORD
// =====================================================

static int FindFrozenVehicle(int ref)
{
    for (int i = 0; i < g_FrozenVehicleCount; ++i)
        if (g_FrozenVehicles[i].ref == ref)
            return i;

    return -1;
}

static bool AddFrozenVehicle(CVehicle* vehicle)
{
    if (!vehicle)
        return false;

    int ref = CPools::GetVehicleRef(vehicle);

    if (ref < 0)
        return false;

    if (FindFrozenVehicle(ref) >= 0)
        return true;

    if (g_FrozenVehicleCount >= MAX_FROZEN_VEHICLES)
        return false;

    FrozenVehicleRecord& record =
        g_FrozenVehicles[g_FrozenVehicleCount++];

    record.ref = ref;
    record.oldMove = vehicle->bDisableMoveForce;
    record.oldTurn = vehicle->bDisableTurnForce;

    vehicle->bDisableMoveForce = true;
    vehicle->bDisableTurnForce = true;

    vehicle->m_vecMoveSpeed.x = 0.0f;
    vehicle->m_vecMoveSpeed.y = 0.0f;
    vehicle->m_vecMoveSpeed.z = 0.0f;

    vehicle->m_vecTurnSpeed.x = 0.0f;
    vehicle->m_vecTurnSpeed.y = 0.0f;
    vehicle->m_vecTurnSpeed.z = 0.0f;

    return true;
}

static void RemoveFrozenVehicle(int index)
{
    if (index < 0 || index >= g_FrozenVehicleCount)
        return;

    FrozenVehicleRecord record = g_FrozenVehicles[index];

    CVehicle* vehicle = CPools::GetVehicle(record.ref);

    if (vehicle)
    {
        vehicle->bDisableMoveForce = record.oldMove;
        vehicle->bDisableTurnForce = record.oldTurn;

        vehicle->m_vecMoveSpeed.x = 0.0f;
        vehicle->m_vecMoveSpeed.y = 0.0f;
        vehicle->m_vecMoveSpeed.z = 0.0f;

        vehicle->m_vecTurnSpeed.x = 0.0f;
        vehicle->m_vecTurnSpeed.y = 0.0f;
        vehicle->m_vecTurnSpeed.z = 0.0f;
    }

    for (int i = index; i < g_FrozenVehicleCount - 1; ++i)
        g_FrozenVehicles[i] = g_FrozenVehicles[i + 1];

    --g_FrozenVehicleCount;
}

// =====================================================
// FREEZE ACTIONS
// =====================================================

static void FreezeNearest()
{
    CPed* ped = FindNearestNPC();

    if (!ped)
    {
        logger->Info("NPC not found");
        return;
    }

    int ref = CPools::GetPedRef(ped);

    if (AddFrozenPed(ped))
    {
        g_SelectedPedRef = ref;
        logger->Info("NPC frozen");
    }
}

static void UnfreezeSelected()
{
    if (g_SelectedPedRef < 0)
        return;

    int index = FindFrozenPed(g_SelectedPedRef);

    if (index >= 0)
        RemoveFrozenPed(index);

    g_SelectedPedRef = -1;
    logger->Info("NPC unfrozen");
}

static void FreezeAll()
{
    if (CPools::ms_pPedPool)
    {
        CPed* player = GetPlayer();
        CPedPool* pool = CPools::ms_pPedPool;

        for (int i = 0; i < pool->GetSize(); ++i)
        {
            CPed* ped = pool->GetAt(i);

            if (!ped || ped == player ||
                ped->IsPlayer() || !ped->IsAlive())
                continue;

            AddFrozenPed(ped);
        }
    }

    if (CPools::ms_pVehiclePool)
    {
        CVehiclePool* pool = CPools::ms_pVehiclePool;

        for (int i = 0; i < pool->GetSize(); ++i)
        {
            CVehicle* vehicle = pool->GetAt(i);

            if (!vehicle)
                continue;

            AddFrozenVehicle(vehicle);
        }
    }

    logger->Info("Time Stop activated");
}

static void UnfreezeAll()
{
    while (g_FrozenPedCount > 0)
        RemoveFrozenPed(g_FrozenPedCount - 1);

    while (g_FrozenVehicleCount > 0)
        RemoveFrozenVehicle(g_FrozenVehicleCount - 1);

    g_SelectedPedRef = -1;

    logger->Info("Time Stop deactivated");
}

// =====================================================
// DRAW
// =====================================================

static void DrawRect(float x, float y, float w, float h, CRGBA color)
{
    CSprite2d::DrawRect(
        CRect(x, y, x + w, y + h),
        color
    );
}

static void DrawTextSafe(float x, float y, float scale, const char* value)
{
    CFont::PCSetFontStyle(FONT_GOTHIC);

    CFont::Details.Color = CRGBA(255, 255, 255, 255);
    CFont::Details.Justify = 0;
    CFont::Details.Centre = 0;
    CFont::Details.RightJustify = 0;
    CFont::Details.Background = 0;
    CFont::Details.BackgroundOutline = 0;
    CFont::Details.Shadow = 0;
    CFont::Details.EdgeAmount = 0;
    CFont::Details.Proportional = 1;
    CFont::Details.ScaleX = scale;
    CFont::Details.ScaleY = scale;

    CFont::PrintString(x, y, value);
}

// =====================================================
// MENU ROW
// =====================================================

static void DrawMenuRow(
    float x, float y,
    const char* label,
    const char* status,
    bool active)
{
    DrawRect(x, y, ITEM_W, ITEM_H,
        CRGBA(5, 5, 10, 235));

    DrawRect(x + 1, y + 1, ITEM_W - 2, ITEM_H - 2,
        CRGBA(17, 16, 25, 245));

    DrawRect(x + 2, y + 2, 4, ITEM_H - 4,
        active
            ? CRGBA(151, 72, 255, 255)
            : CRGBA(75, 53, 112, 220));

    DrawTextSafe(x + 13, y + 14, 0.62f, label);

    DrawRect(x + ITEM_W - 100, y + 8, 88, 27,
        active
            ? CRGBA(72, 35, 115, 255)
            : CRGBA(35, 34, 43, 245));

    DrawTextSafe(x + ITEM_W - 94, y + 15, 0.48f, status);
}

// =====================================================
// DRAW MENU
// =====================================================

static void OnDrawing()
{
    DrawRect(BUTTON_X + 2, BUTTON_Y + 3,
        BUTTON_SIZE, BUTTON_SIZE,
        CRGBA(0, 0, 0, 150));

    DrawRect(BUTTON_X, BUTTON_Y,
        BUTTON_SIZE, BUTTON_SIZE,
        CRGBA(112, 48, 205, 255));

    DrawRect(BUTTON_X + 3, BUTTON_Y + 3,
        48, 48,
        CRGBA(13, 10, 22, 250));

    DrawTextSafe(BUTTON_X + 18, BUTTON_Y + 13, 1.05f, "N");

    if (!g_MenuOpen)
        return;

    DrawRect(MENU_X, MENU_Y, MENU_W, MENU_H,
        CRGBA(0, 0, 0, 210));

    DrawRect(MENU_X + 2, MENU_Y + 2,
        MENU_W - 4, MENU_H - 4,
        CRGBA(13, 12, 19, 248));

    DrawRect(MENU_X + 2, MENU_Y + 2,
        MENU_W - 4, 4,
        CRGBA(145, 68, 245, 255));

    DrawTextSafe(MENU_X + 17, MENU_Y + 16, 0.92f,
        "KAYS NPC CONTROL");

    DrawTextSafe(MENU_X + 18, MENU_Y + 39, 0.55f,
        "FREEZE  |  CONTROL  |  TIME STOP");

    DrawTextSafe(MENU_X + MENU_W - 48, MENU_Y + 17,
        0.58f, "V2");

    DrawRect(MENU_X + 14, MENU_Y + 61,
        MENU_W - 28, 2,
        CRGBA(112, 53, 190, 255));

    const float firstY = MENU_Y + 72.0f;
    const float step = ITEM_H + ITEM_GAP;

    bool hasSelected = g_SelectedPedRef >= 0;
    bool hasFrozen = g_FrozenPedCount > 0 ||
                     g_FrozenVehicleCount > 0;

    DrawMenuRow(ITEM_X, firstY,
        "FREEZE NPC",
        hasSelected ? "SELECTED" : "READY",
        hasSelected);

    DrawMenuRow(ITEM_X, firstY + step,
        "UNFREEZE NPC",
        hasSelected ? "READY" : "WAIT",
        hasSelected);

    DrawMenuRow(ITEM_X, firstY + step * 2,
        "FREEZE ALL",
        hasFrozen ? "ACTIVE" : "READY",
        hasFrozen);

    DrawMenuRow(ITEM_X, firstY + step * 3,
        "UNFREEZE ALL",
        hasFrozen ? "READY" : "CLEAR",
        false);

    DrawRect(MENU_X + 14, MENU_Y + 278,
        MENU_W - 28, 2,
        CRGBA(112, 53, 190, 255));

    char countText[64];

    snprintf(countText, sizeof(countText),
        "NPC: %d", g_FrozenPedCount);

    DrawTextSafe(MENU_X + 18, MENU_Y + 289,
        0.58f, countText);

    snprintf(countText, sizeof(countText),
        "VEHICLES: %d", g_FrozenVehicleCount);

    DrawTextSafe(MENU_X + 180, MENU_Y + 289,
        0.58f, countText);

    DrawTextSafe(MENU_X + 18, MENU_Y + 316,
        0.55f, "KAYS MOD  |  ANDROID 32-BIT");
}

// =====================================================
// TOUCH
// =====================================================

static bool IsInside(
    float x, float y,
    float left, float top,
    float right, float bottom)
{
    return x >= left && x <= right &&
           y >= top && y <= bottom;
}

static void HandleMenuTap(int x, int y)
{
    const float firstY = MENU_Y + 72.0f;
    const float step = ITEM_H + ITEM_GAP;

    if (IsInside(x, y,
        ITEM_X, firstY,
        ITEM_X + ITEM_W, firstY + ITEM_H))
    {
        FreezeNearest();
    }
    else if (IsInside(x, y,
        ITEM_X, firstY + step,
        ITEM_X + ITEM_W, firstY + step + ITEM_H))
    {
        UnfreezeSelected();
    }
    else if (IsInside(x, y,
        ITEM_X, firstY + step * 2,
        ITEM_X + ITEM_W, firstY + step * 2 + ITEM_H))
    {
        FreezeAll();
    }
    else if (IsInside(x, y,
        ITEM_X, firstY + step * 3,
        ITEM_X + ITEM_W, firstY + step * 3 + ITEM_H))
    {
        UnfreezeAll();
    }
}

static void OnTouch(int actionType, int trackNum, int x, int y)
{
    if (actionType != 1)
        return;

    if (g_MenuOpen)
    {
        if (IsInside(x, y,
            BUTTON_X, BUTTON_Y,
            BUTTON_X + BUTTON_SIZE,
            BUTTON_Y + BUTTON_SIZE))
        {
            g_MenuOpen = false;
        }
        else
        {
            HandleMenuTap(x, y);
        }

        return;
    }

    if (IsInside(x, y,
        BUTTON_X, BUTTON_Y,
        BUTTON_X + BUTTON_SIZE,
        BUTTON_Y + BUTTON_SIZE))
    {
        g_MenuOpen = true;
    }
}

// =====================================================
// GAME UPDATE
// =====================================================

static void OnGameUpdate()
{
    for (int i = 0; i < g_FrozenPedCount;)
    {
        CPed* ped = CPools::GetPed(g_FrozenPeds[i].ref);

        if (!ped || !ped->IsAlive())
        {
            for (int j = i; j < g_FrozenPedCount - 1; ++j)
                g_FrozenPeds[j] = g_FrozenPeds[j + 1];

            --g_FrozenPedCount;
            continue;
        }

        ped->bDisableMoveForce = true;
        ped->bDisableTurnForce = true;

        ped->m_vecMoveSpeed.x = 0.0f;
        ped->m_vecMoveSpeed.y = 0.0f;
        ped->m_vecMoveSpeed.z = 0.0f;

        ped->m_vecTurnSpeed.x = 0.0f;
        ped->m_vecTurnSpeed.y = 0.0f;
        ped->m_vecTurnSpeed.z = 0.0f;

        ped->ClearAimFlag();

        ++i;
    }

    for (int i = 0; i < g_FrozenVehicleCount;)
    {
        CVehicle* vehicle =
            CPools::GetVehicle(g_FrozenVehicles[i].ref);

        if (!vehicle)
        {
            for (int j = i; j < g_FrozenVehicleCount - 1; ++j)
                g_FrozenVehicles[j] = g_FrozenVehicles[j + 1];

            --g_FrozenVehicleCount;
            continue;
        }

        vehicle->bDisableMoveForce = true;
        vehicle->bDisableTurnForce = true;

        vehicle->m_vecMoveSpeed.x = 0.0f;
        vehicle->m_vecMoveSpeed.y = 0.0f;
        vehicle->m_vecMoveSpeed.z = 0.0f;

        vehicle->m_vecTurnSpeed.x = 0.0f;
        vehicle->m_vecTurnSpeed.y = 0.0f;
        vehicle->m_vecTurnSpeed.z = 0.0f;

        ++i;
    }

    if (g_SelectedPedRef >= 0 &&
        FindFrozenPed(g_SelectedPedRef) < 0)
    {
        g_SelectedPedRef = -1;
    }
}

// =====================================================
// LOAD
// =====================================================

ON_MOD_LOAD()
{
    logger->SetTag("Kays NPC Control");

    Events::gameLogicUpdateEvent += OnGameUpdate;
    Events::drawingEvent += OnDrawing;
    Events::touchScreenEvent += OnTouch;

    logger->Info("Kays NPC Control 1.2 loaded");
}
