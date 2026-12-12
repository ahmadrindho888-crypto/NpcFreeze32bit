
#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>

#include <aml-psdk/game_sa/plugin.h>
#include <aml-psdk/game_sa/Events.h>
#include <aml-psdk/game_sa/entity/Ped.h>
#include <aml-psdk/game_sa/other/Pools.h>
#include <aml-psdk/game_sa/engine/Sprite2d.h>
#include <aml-psdk/game_sa/engine/Font.h>

MYMODCFG(net.kays.npccontrol, Kays NPC Control, 1.1, Kays)

static const int MAX_FROZEN_PEDS = 128;

struct FrozenPedRecord
{
    int ref;
    bool oldDisableMoveForce;
    bool oldDisableTurnForce;
};

static FrozenPedRecord g_Frozen[MAX_FROZEN_PEDS];
static int g_FrozenCount = 0;
static int g_SelectedPedRef = -1;
static bool g_MenuOpen = false;

// =====================================================
// BUTTON N
// =====================================================

static const float BUTTON_X = 35.0f;
static const float BUTTON_Y = 120.0f;
static const float BUTTON_SIZE = 54.0f;

// =====================================================
// MENU SIZE
// =====================================================

static const float MENU_X = BUTTON_X + 65.0f;
static const float MENU_Y = BUTTON_Y;
static const float MENU_W = 340.0f;
static const float MENU_H = 360.0f;

static const float ITEM_X = MENU_X + 15.0f;
static const float ITEM_W = 310.0f;
static const float ITEM_H = 46.0f;
static const float ITEM_GAP = 9.0f;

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
// FIND NEAREST NPC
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

        float distance =
            dx * dx + dy * dy + dz * dz;

        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearest = ped;
        }
    }

    return nearest;
}

// =====================================================
// FROZEN PED LIST
// =====================================================

static int FindFrozenIndex(int ref)
{
    for (int i = 0; i < g_FrozenCount; ++i)
    {
        if (g_Frozen[i].ref == ref)
            return i;
    }

    return -1;
}

// =====================================================
// FREEZE NPC
// =====================================================

static bool AddFrozenPed(CPed* ped)
{
    if (!ped || !ped->IsAlive())
        return false;

    int ref = CPools::GetPedRef(ped);

    if (ref < 0)
        return false;

    if (FindFrozenIndex(ref) >= 0)
        return true;

    if (g_FrozenCount >= MAX_FROZEN_PEDS)
        return false;

    FrozenPedRecord& record =
        g_Frozen[g_FrozenCount++];

    record.ref = ref;
    record.oldDisableMoveForce =
        ped->bDisableMoveForce;
    record.oldDisableTurnForce =
        ped->bDisableTurnForce;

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

// =====================================================
// UNFREEZE NPC
// =====================================================

static void RestoreFrozenIndex(int index)
{
    if (index < 0 || index >= g_FrozenCount)
        return;

    FrozenPedRecord record = g_Frozen[index];

    CPed* ped = CPools::GetPed(record.ref);

    if (ped)
    {
        ped->bDisableMoveForce =
            record.oldDisableMoveForce;

        ped->bDisableTurnForce =
            record.oldDisableTurnForce;

        ped->m_vecMoveSpeed.x = 0.0f;
        ped->m_vecMoveSpeed.y = 0.0f;
        ped->m_vecMoveSpeed.z = 0.0f;

        ped->m_vecTurnSpeed.x = 0.0f;
        ped->m_vecTurnSpeed.y = 0.0f;
        ped->m_vecTurnSpeed.z = 0.0f;

        ped->RestartNonPartialAnims();
    }

    for (int i = index; i < g_FrozenCount - 1; ++i)
        g_Frozen[i] = g_Frozen[i + 1];

    --g_FrozenCount;
}

// =====================================================
// FREEZE NEAREST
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

// =====================================================
// UNFREEZE SELECTED
// =====================================================

static void UnfreezeSelected()
{
    if (g_SelectedPedRef < 0)
        return;

    int index =
        FindFrozenIndex(g_SelectedPedRef);

    if (index >= 0)
        RestoreFrozenIndex(index);

    g_SelectedPedRef = -1;

    logger->Info("NPC unfrozen");
}

// =====================================================
// FREEZE ALL
// =====================================================

static void FreezeAll()
{
    if (!CPools::ms_pPedPool)
        return;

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

    logger->Info("Freeze All complete");
}

// =====================================================
// UNFREEZE ALL
// =====================================================

static void UnfreezeAll()
{
    while (g_FrozenCount > 0)
        RestoreFrozenIndex(g_FrozenCount - 1);

    g_SelectedPedRef = -1;

    logger->Info("Unfreeze All complete");
}

// =====================================================
// DRAW RECTANGLE
// =====================================================

static void DrawRect(
    float x, float y,
    float w, float h,
    CRGBA color)
{
    CSprite2d::DrawRect(
        CRect(x, y, x + w, y + h),
        color
    );
}

// =====================================================
// SAFE FONT
// =====================================================

static void DrawTextSafe(
    float x, float y,
    float scale,
    const char* value)
{
    CFont::PCSetFontStyle(FONT_GOTHIC);

    // Set font color to white.
    CFont::Details.Color =
        CRGBA(255, 255, 255, 255);

    // Reset text alignment.
    CFont::Details.Justify = 0;
    CFont::Details.Centre = 0;
    CFont::Details.RightJustify = 0;

    // Reset background.
    CFont::Details.Background = 0;
    CFont::Details.BackgroundOutline = 0;

    // Reset font effects.
    CFont::Details.Shadow = 0;
    CFont::Details.EdgeAmount = 0;

    // Font configuration.
    CFont::Details.Proportional = 1;
    CFont::Details.ScaleX = scale;
    CFont::Details.ScaleY = scale;

    CFont::PrintString(x, y, value);
}

// =====================================================
// MENU BUTTON
// =====================================================

static void DrawMenuButton(
    float x, float y,
    const char* label)
{
    DrawRect(
        x, y,
        ITEM_W, ITEM_H,
        CRGBA(0, 145, 255, 245)
    );

    DrawRect(
        x + 2, y + 2,
        ITEM_W - 4, ITEM_H - 4,
        CRGBA(12, 20, 34, 250)
    );

    DrawTextSafe(
        x + 16.0f,
        y + 13.0f,
        0.85f,
        label
    );
}

// =====================================================
// DRAW MENU
// =====================================================

static void OnDrawing()
{
    // N BUTTON
    DrawRect(
        BUTTON_X + 2, BUTTON_Y + 3,
        BUTTON_SIZE, BUTTON_SIZE,
        CRGBA(0, 0, 0, 130)
    );

    DrawRect(
        BUTTON_X, BUTTON_Y,
        BUTTON_SIZE, BUTTON_SIZE,
        CRGBA(0, 150, 255, 245)
    );

    DrawRect(
        BUTTON_X + 3, BUTTON_Y + 3,
        48, 48,
        CRGBA(9, 20, 38, 245)
    );

    DrawTextSafe(
        BUTTON_X + 18,
        BUTTON_Y + 13,
        1.05f,
        "N"
    );

    if (!g_MenuOpen)
        return;

    // MAIN PANEL
    DrawRect(
        MENU_X, MENU_Y,
        MENU_W, MENU_H,
        CRGBA(0, 0, 0, 190)
    );

    DrawRect(
        MENU_X + 3, MENU_Y + 3,
        MENU_W - 6, MENU_H - 6,
        CRGBA(12, 23, 40, 250)
    );

    // TITLE
    DrawTextSafe(
        MENU_X + 20,
        MENU_Y + 17,
        1.0f,
        "KAYS NPC CONTROL"
    );

    // TITLE LINE
    DrawRect(
        MENU_X + 15,
        MENU_Y + 48,
        MENU_W - 30,
        3,
        CRGBA(0, 145, 255, 245)
    );

    float firstY = MENU_Y + 65.0f;

    DrawMenuButton(
        ITEM_X, firstY,
        "FREEZE NPC [1]"
    );

    DrawMenuButton(
        ITEM_X, firstY + 55,
        "UNFREEZE NPC"
    );

    DrawMenuButton(
        ITEM_X, firstY + 110,
        "FREEZE ALL"
    );

    DrawMenuButton(
        ITEM_X, firstY + 165,
        "UNFREEZE ALL"
    );

    DrawMenuButton(
        ITEM_X, firstY + 220,
        "CREDIT : WINTERS"
    );
}

// =====================================================
// TOUCH DETECTION
// =====================================================

static bool IsInside(
    float x, float y,
    float left, float top,
    float right, float bottom)
{
    return x >= left && x <= right &&
           y >= top && y <= bottom;
}

// =====================================================
// MENU ACTIONS
// =====================================================

static void HandleMenuTap(int x, int y)
{
    float firstY = MENU_Y + 65.0f;

    if (IsInside(
        x, y,
        ITEM_X, firstY,
        ITEM_X + ITEM_W,
        firstY + ITEM_H))
    {
        FreezeNearest();
    }
    else if (IsInside(
        x, y,
        ITEM_X, firstY + 55,
        ITEM_X + ITEM_W,
        firstY + 55 + ITEM_H))
    {
        UnfreezeSelected();
    }
    else if (IsInside(
        x, y,
        ITEM_X, firstY + 110,
        ITEM_X + ITEM_W,
        firstY + 110 + ITEM_H))
    {
        FreezeAll();
    }
    else if (IsInside(
        x, y,
        ITEM_X, firstY + 165,
        ITEM_X + ITEM_W,
        firstY + 165 + ITEM_H))
    {
        UnfreezeAll();
    }
}

// =====================================================
// TOUCH EVENT
// =====================================================

static void OnTouch(
    int actionType,
    int trackNum,
    int x,
    int y)
{
    if (actionType != 1)
        return;

    if (g_MenuOpen)
    {
        if (IsInside(
            x, y,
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

    if (IsInside(
        x, y,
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
    for (int i = 0; i < g_FrozenCount; )
    {
        CPed* ped =
            CPools::GetPed(g_Frozen[i].ref);

        if (!ped || !ped->IsAlive())
        {
            for (int j = i; j < g_FrozenCount - 1; ++j)
                g_Frozen[j] = g_Frozen[j + 1];

            --g_FrozenCount;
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

    if (g_SelectedPedRef >= 0 &&
        FindFrozenIndex(g_SelectedPedRef) < 0)
    {
        g_SelectedPedRef = -1;
    }
}

// =====================================================
// MOD LOAD
// =====================================================

ON_MOD_LOAD()
{
    logger->SetTag("Kays NPC Control");

    Events::gameLogicUpdateEvent += OnGameUpdate;
    Events::drawingEvent += OnDrawing;
    Events::touchScreenEvent += OnTouch;

    logger->Info("Kays NPC Control loaded");
}
