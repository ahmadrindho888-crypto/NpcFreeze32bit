#include <mod/amlmod.h>
#include <mod/logger.h>
#include <mod/config.h>

#include <aml-psdk/game_sa/plugin.h>
#include <aml-psdk/game_sa/Events.h>
#include <aml-psdk/game_sa/entity/Ped.h>
#include <aml-psdk/game_sa/other/Pools.h>

MYMODCFG(net.kays.npcfreeze, Kays NPC Freeze, 1.0, Kays)

static int g_FrozenPedRef = -1;
static bool g_IsFrozen = false;

// Tombol sentuh virtual
static const int BTN_LEFT   = 20;
static const int BTN_RIGHT  = 220;
static const int BTN_TOP    = 100;
static const int BTN_BOTTOM = 170;

static CPed* GetPlayer()
{
    using FindPlayerPed_t = CPed* (*)(int);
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

    for (int i = 0; i < pool->GetSize(); i++)
    {
        CPed* ped = pool->GetAt(i);

        if (!ped || ped == player || ped->IsPlayer())
            continue;

        if (!ped->IsAlive())
            continue;

        CVector a = player->GetPosition();
        CVector b = ped->GetPosition();

        float x = a.x - b.x;
        float y = a.y - b.y;
        float z = a.z - b.z;

        float distance = x*x + y*y + z*z;

        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearest = ped;
        }
    }

    return nearest;
}

static void ApplyFreeze()
{
    if (!g_IsFrozen || g_FrozenPedRef < 0)
        return;

    CPed* ped = CPools::GetPed(g_FrozenPedRef);

    if (!ped || !ped->IsAlive())
    {
        g_FrozenPedRef = -1;
        g_IsFrozen = false;
        return;
    }

    // Menghentikan gerakan fisik.
    ped->bDisableMoveForce = true;
    ped->bDisableTurnForce = true;

    ped->m_vecMoveSpeed.x = 0.0f;
    ped->m_vecMoveSpeed.y = 0.0f;
    ped->m_vecMoveSpeed.z = 0.0f;

    ped->m_vecTurnSpeed.x = 0.0f;
    ped->m_vecTurnSpeed.y = 0.0f;
    ped->m_vecTurnSpeed.z = 0.0f;
}

static void FreezeNearest()
{
    CPed* ped = FindNearestNPC();

    if (!ped)
    {
        logger->Info("NPC Freeze: NPC tidak ditemukan");
        return;
    }

    g_FrozenPedRef = CPools::GetPedRef(ped);
    g_IsFrozen = true;

    ApplyFreeze();

    logger->Info("NPC Freeze: NPC dipilih");
}

static void UnfreezeNPC()
{
    if (g_FrozenPedRef < 0)
        return;

    CPed* ped = CPools::GetPed(g_FrozenPedRef);

    if (ped)
    {
        ped->bDisableMoveForce = false;
        ped->bDisableTurnForce = false;
    }

    g_FrozenPedRef = -1;
    g_IsFrozen = false;

    logger->Info("NPC Freeze: NPC dilepas");
}

static void OnGameUpdate()
{
    ApplyFreeze();
}

static void OnTouch(
    int actionType,
    int trackNum,
    int x,
    int y
)
{
    // ACTION_UP = 1
    if (actionType != 1)
        return;

    if (x < BTN_LEFT || x > BTN_RIGHT ||
        y < BTN_TOP || y > BTN_BOTTOM)
        return;

    if (g_IsFrozen)
        UnfreezeNPC();
    else
        FreezeNearest();
}

ON_MOD_LOAD()
{
    logger->SetTag("Kays NPC Freeze");

    Events::gameLogicUpdateEvent += OnGameUpdate;
    Events::touchScreenEvent += OnTouch;

    logger->Info("Kays NPC Freeze loaded");
}
