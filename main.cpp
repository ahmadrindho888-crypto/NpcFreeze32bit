#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>

#include <aml-psdk/game_sa/plugin.h>
#include <aml-psdk/game_sa/Events.h>
#include <aml-psdk/game_sa/entity/Ped.h>
#include <aml-psdk/game_sa/other/Pools.h>
#include <aml-psdk/game_sa/engine/Sprite2d.h>

#include <time.h>

MYMODCFG(net.kays.npccontrol, Kays NPC Control, 1.2, Kays)

static const int MAX_FROZEN_PEDS = 128;
static const long long DOUBLE_TAP_MS = 350;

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
static bool g_PendingTap = false;
static long long g_FirstTapTime = 0;

static float g_ButtonX = 35.0f;
static float g_ButtonY = 120.0f;

static float g_DragOffsetX = 0.0f;
static float g_DragOffsetY = 0.0f;

static bool g_ButtonHeld = false;
static bool g_Dragging = false;

static long long NowMs()
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);

    return (long long)ts.tv_sec * 1000LL +
           (long long)ts.tv_nsec / 1000000LL;
}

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

static int FindFrozenIndex(int ref)
{
    for (int i = 0; i < g_FrozenCount; ++i)
    {
        if (g_Frozen[i].ref == ref)
            return i;
    }

    return -1;
}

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
    {
        logger->Info("NPC Control: maximum NPC reached");
        return false;
    }

    FrozenPedRecord& record = g_Frozen[g_FrozenCount++];

    record.ref = ref;
    record.oldDisableMoveForce = ped->bDisableMoveForce;
    record.oldDisableTurnForce = ped->bDisableTurnForce;

    ped->bDisableMoveForce = true;
    ped->bDisableTurnForce = true;

    ped->m_vecMoveSpeed.x = 0.0f;
    ped->m_vecMoveSpeed.y = 0.0f;
    ped->m_vecMoveSpeed.z = 0.0f;

    ped->m_vecTurnSpeed.x = 0.0f;
    ped->m_vecTurnSpeed.y = 0.0f;
    ped->m_vecTurnSpeed.z = 0.0f;

    ped->StopNonPartialAnims();

    return true;
}

static void RestoreFrozenIndex(int index)
{
    if (index < 0 || index >= g_FrozenCount)
        return;

    FrozenPedRecord record = g_Frozen[index];

    CPed* ped = CPools::GetPed(record.ref);

    if (ped)
    {
        ped->bDisableMoveForce = record.oldDisableMoveForce;
        ped->bDisableTurnForce = record.oldDisableTurnForce;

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

static void FreezeNearest()
{
    CPed* ped = FindNearestNPC();

    if (!ped)
    {
        logger->Info("NPC Control: NPC not found");
        return;
    }

    int ref = CPools::GetPedRef(ped);

    if (AddFrozenPed(ped))
    {
        g_SelectedPedRef = ref;
        logger->Info("NPC Control: nearest NPC frozen");
    }
}

static void UnfreezeSelected()
{
    if (g_SelectedPedRef < 0)
        return;

    int index = FindFrozenIndex(g_SelectedPedRef);

    if (index >= 0)
        RestoreFrozenIndex(index);

    g_SelectedPedRef = -1;

    logger->Info("NPC Control: selected NPC unfrozen");
}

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

    logger->Info("NPC Control: Freeze All complete");
}

static void UnfreezeAll()
{
    while (g_FrozenCount > 0)
        RestoreFrozenIndex(g_FrozenCount - 1);

    g_SelectedPedRef = -1;

    logger->Info("NPC Control: Unfreeze All complete");
}

// DRAWING

static void DrawRect(
    float x,
    float y,
    float w,
    float h,
    CRGBA color
)
{
    CSprite2d::DrawRect(
        CRect(x, y, x + w, y + h),
        color
    );
}

static void DrawButton(
    float x,
    float y,
    float w,
    float h
)
{
    DrawRect(
        x + 2,
        y + 2,
        w,
        h,
        CRGBA(0, 0, 0, 130)
    );

    DrawRect(
        x,
        y,
        w,
        h,
        CRGBA(0, 145, 255, 235)
    );

    DrawRect(
        x + 2,
        y + 2,
        w - 4,
        h - 4,
        CRGBA(12, 20, 34, 245)
    );
}

static void OnDrawing()
{
    // Floating N button

    DrawRect(
        g_ButtonX + 2,
        g_ButtonY + 3,
        54,
        54,
        CRGBA(0, 0, 0, 130)
    );

    DrawRect(
        g_ButtonX,
        g_ButtonY,
        54,
        54,
        CRGBA(0, 150, 255, 245)
    );

    DrawRect(
        g_ButtonX + 3,
        g_ButtonY + 3,
        48,
        48,
        CRGBA(9, 20, 38, 245)
    );

    // N icon represented by a simple blue mark

    DrawRect(
        g_ButtonX + 15,
        g_ButtonY + 12,
        5,
        30,
        CRGBA(80, 195, 255, 255)
    );

    DrawRect(
        g_ButtonX + 34,
        g_ButtonY + 12,
        5,
        30,
        CRGBA(80, 195, 255, 255)
    );

    DrawRect(
        g_ButtonX + 18,
        g_ButtonY + 12,
        5,
        30,
        CRGBA(80, 195, 255, 255)
    );

    if (!g_MenuOpen)
        return;

    float x = g_ButtonX + 65.0f;
    float y = g_ButtonY;

    // Menu background

    DrawRect(
        x,
        y,
        205,
        205,
        CRGBA(0, 0, 0, 170)
    );

    DrawRect(
        x + 2,
        y + 2,
        201,
        201,
        CRGBA(12, 23, 40, 245)
    );

    // Menu header

    DrawRect(
        x + 10,
        y + 10,
        185,
        4,
        CRGBA(0, 150, 255, 255)
    );

    // FREEZE NPC

    DrawButton(
        x + 10,
        y + 36,
        185,
        29
    );

    // UNFREEZE NPC

    DrawButton(
        x + 10,
        y + 71,
        185,
        29
    );

    // FREEZE ALL

    DrawButton(
        x + 10,
        y + 106,
        185,
        29
    );

    // UNFREEZE ALL

    DrawButton(
        x + 10,
        y + 141,
        185,
        29
    );

    // CLOSE

    DrawButton(
        x + 10,
        y + 176,
        185,
        22
    );
}

// TOUCH HELPERS

static bool IsInside(
    float x,
    float y,
    float left,
    float top,
    float right,
    float bottom
)
{
    return (
        x >= left &&
        x <= right &&
        y >= top &&
        y <= bottom
    );
}

static void HandleMenuTap(int x, int y)
{
    float mx = g_ButtonX + 65.0f;
    float my = g_ButtonY;

    if (IsInside(
        x, y,
        mx + 10, my + 36,
        mx + 195, my + 65
    ))
    {
        FreezeNearest();
    }
    else if (IsInside(
        x, y,
        mx + 10, my + 71,
        mx + 195, my + 100
    ))
    {
        UnfreezeSelected();
    }
    else if (IsInside(
        x, y,
        mx + 10, my + 106,
        mx + 195, my + 135
    ))
    {
        FreezeAll();
    }
    else if (IsInside(
        x, y,
        mx + 10, my + 141,
        mx + 195, my + 170
    ))
    {
        UnfreezeAll();
    }
    else if (IsInside(
        x, y,
        mx + 10, my + 176,
        mx + 195, my + 202
    ))
    {
        g_MenuOpen = false;
    }
}

// TOUCH EVENT

static void OnTouch(
    int actionType,
    int trackNum,
    int x,
    int y
)
{
    // ACTION_DOWN

    if (actionType == 0)
    {
        if (IsInside(
            x,
            y,
            g_ButtonX,
            g_ButtonY,
            g_ButtonX + 54,
            g_ButtonY + 54
        ))
        {
            g_ButtonHeld = true;
            g_Dragging = false;

            g_DragOffsetX = x - g_ButtonX;
            g_DragOffsetY = y - g_ButtonY;
        }

        return;
    }

    // ACTION_MOVE

    if (actionType == 2 && g_ButtonHeld)
    {
        float nx = (float)x - g_DragOffsetX;
        float ny = (float)y - g_DragOffsetY;

        if (nx < 0.0f)
            nx = 0.0f;

        if (ny < 0.0f)
            ny = 0.0f;

        if (nx > 700.0f)
            nx = 700.0f;

        if (ny > 400.0f)
            ny = 400.0f;

        if (nx != g_ButtonX || ny != g_ButtonY)
            g_Dragging = true;

        g_ButtonX = nx;
        g_ButtonY = ny;

        return;
    }

    // ACTION_UP

    if (actionType != 1)
        return;

    if (g_ButtonHeld)
    {
        g_ButtonHeld = false;

        if (g_Dragging)
        {
            g_Dragging = false;
            return;
        }

        if (g_MenuOpen)
        {
            HandleMenuTap(x, y);
            return;
        }

        long long now = NowMs();

        if (
            g_PendingTap &&
            now - g_FirstTapTime <= DOUBLE_TAP_MS
        )
        {
            g_PendingTap = false;
            g_MenuOpen = true;
        }
        else
        {
            g_PendingTap = true;
            g_FirstTapTime = now;
        }

        return;
    }

    if (g_MenuOpen)
        HandleMenuTap(x, y);
}

// GAME UPDATE

static void OnGameUpdate()
{
    // Single tap = freeze nearest NPC
    // Double tap = open menu

    if (
        g_PendingTap &&
        NowMs() - g_FirstTapTime > DOUBLE_TAP_MS
    )
    {
        g_PendingTap = false;
        FreezeNearest();
    }

    // Maintain frozen NPC state

    for (int i = 0; i < g_FrozenCount;)
    {
        CPed* ped = CPools::GetPed(g_Frozen[i].ref);

        if (!ped || !ped->IsAlive())
        {
            for (
                int j = i;
                j < g_FrozenCount - 1;
                ++j
            )
            {
                g_Frozen[j] = g_Frozen[j + 1];
            }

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

        ++i;
    }

    if (
        g_SelectedPedRef >= 0 &&
        FindFrozenIndex(g_SelectedPedRef) < 0
    )
    {
        g_SelectedPedRef = -1;
    }
}

// MOD LOAD

ON_MOD_LOAD()
{
    logger->SetTag("Kays NPC Control");

    Events::gameLogicUpdateEvent += OnGameUpdate;
    Events::drawingEvent += OnDrawing;

    // Register touch callback BEFORE original GTA touch handler.
    Events::touchScreenEvent.before += OnTouch;

    logger->Info("Kays NPC Control 1.2 loaded");
}
