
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

// Tombol N tetap seperti versi sebelumnya.
static const float BUTTON_X = 35.0f;
static const float BUTTON_Y = 120.0f;
static const float BUTTON_SIZE = 54.0f;

// Panel menu diperbesar.
static const float MENU_X = BUTTON_X + 65.0f;
static const float MENU_Y = BUTTON_Y;
static const float MENU_W = 240.0f;
static const float MENU_H = 250.0f;

static const float ITEM_X = MENU_X + 10.0f;
static const float ITEM_W = 220.0f;
static const float ITEM_H = 34.0f;
static const float ITEM_GAP = 8.0f;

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
        return false;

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

    // Percobaan menghentikan status membidik.
    ped->ClearAimFlag();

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
        logger->Info("Kays NPC Control: NPC tidak ditemukan");
        return;
    }

    int ref = CPools::GetPedRef(ped);

    if (AddFrozenPed(ped))
    {
        g_SelectedPedRef = ref;
        logger->Info("NPC dibekukan");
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
    logger->Info("NPC dilepas");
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

    logger->Info("Freeze All selesai");
}

static void UnfreezeAll()
{
    while (g_FrozenCount > 0)
        RestoreFrozenIndex(g_FrozenCount - 1);

    g_SelectedPedRef = -1;
    logger->Info("Unfreeze All selesai");
}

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

// Tetap tidak memakai CFont::SetColor()
// karena sebelumnya pernah menyebabkan crash.
static void DrawTextSafe(
    float x, float y,
    float scale,
    const char* value)
{
    CFont::SetScale(scale);
    CFont::PCSetFontStyle(FONT_GOTHIC);
    CFont::PrintString(x, y, value);
}

static void DrawMenuButton(
    float x, float y,
    const char* label)
{
    DrawRect(
        x, y, ITEM_W, ITEM_H,
        CRGBA(0, 145, 255, 245)
    );

    DrawRect(
        x + 2, y + 2,
        ITEM_W - 4, ITEM_H - 4,
        CRGBA(12, 20, 34, 250)
    );

    // Font lebih kecil dan diberi ruang dari tepi tombol.
    DrawTextSafe(
        x + 13.0f,
        y + 8.0f,
        0.72f,
        label
    );
}

static void OnDrawing()
{
    // Tombol N: posisi dan ukuran tetap.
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

    // Panel menu baru.
    DrawRect(
        MENU_X, MENU_Y,
        MENU_W, MENU_H,
        CRGBA(0, 0, 0, 180)
    );

    DrawRect(
        MENU_X + 2, MENU_Y + 2,
        MENU_W - 4, MENU_H - 4,
        CRGBA(12, 23, 40, 250)
    );

    // Judul.
    DrawTextSafe(
        MENU_X + 14,
        MENU_Y + 12,
        0.78f,
        "KAYS NPC CONTROL"
    );

    // Garis pemisah judul.
    DrawRect(
        MENU_X + 10,
        MENU_Y + 35,
        MENU_W - 20,
        2,
        CRGBA(0, 145, 255, 230)
    );

    float firstY = MENU_Y + 43.0f;

    DrawMenuButton(
        ITEM_X,
        firstY,
        "FREEZE NPC"
    );

    DrawMenuButton(
        ITEM_X,
        firstY + (ITEM_H + ITEM_GAP),
        "UNFREEZE NPC"
    );

    DrawMenuButton(
        ITEM_X,
        firstY + (ITEM_H + ITEM_GAP) * 2,
        "FREEZE ALL"
    );

    DrawMenuButton(
        ITEM_X,
        firstY + (ITEM_H + ITEM_GAP) * 3,
        "UNFREEZE ALL"
    );

    DrawMenuButton(
        ITEM_X,
        firstY + (ITEM_H + ITEM_GAP) * 4,
        "CLOSE"
    );
}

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
    float firstY = MENU_Y + 43.0f;

    if (IsInside(
        x, y,
        ITEM_X, firstY,
        ITEM_X + ITEM_W, firstY + ITEM_H))
    {
        FreezeNearest();
    }
    else if (IsInside(
        x, y,
        ITEM_X, firstY + 42,
        ITEM_X + ITEM_W, firstY + 42 + ITEM_H))
    {
        UnfreezeSelected();
    }
    else if (IsInside(
        x, y,
        ITEM_X, firstY + 84,
        ITEM_X + ITEM_W, firstY + 84 + ITEM_H))
    {
        FreezeAll();
    }
    else if (IsInside(
        x, y,
        ITEM_X, firstY + 126,
        ITEM_X + ITEM_W, firstY + 126 + ITEM_H))
    {
        UnfreezeAll();
    }
    else if (IsInside(
        x, y,
        ITEM_X, firstY + 168,
        ITEM_X + ITEM_W, firstY + 168 + ITEM_H))
    {
        g_MenuOpen = false;
    }
}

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

static void OnGameUpdate()
{
    for (int i = 0; i < g_FrozenCount; )
    {
        CPed* ped = CPools::GetPed(g_Frozen[i].ref);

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

        // Eksperimen: hapus status membidik setiap update.
        ped->ClearAimFlag();

        ++i;
    }

    if (g_SelectedPedRef >= 0 &&
        FindFrozenIndex(g_SelectedPedRef) < 0)
    {
        g_SelectedPedRef = -1;
    }
}

ON_MOD_LOAD()
{
    logger->SetTag("Kays NPC Control");

    Events::gameLogicUpdateEvent += OnGameUpdate;
    Events::drawingEvent += OnDrawing;
    Events::touchScreenEvent += OnTouch;

    logger->Info("Kays NPC Control loaded");
}
