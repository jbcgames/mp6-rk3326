#include <new>
#include "msm_stream.h"
#include "REL/framework/event_manager.h"
#include "REL/framework/timer.h"
#include "REL/framework/random.h"
#include "REL/framework/event.h"
#include "REL/framework/frame_durations.h"
#include "dolphin/types.h"

#include "dolphin/os.h"

#include "REL/framework/model.h"

#include "REL/framework/event_packet.h"

#include "REL/framework/game_object.h"

extern "C"
{
#include "game/hu3d.h"
}

extern "C"
{
#include "game/sprite.h"
}

extern "C"
{
#include "game/data.h"
}

extern "C"
{
#include "game/memory.h"
}

#include "REL/m628DLL/animation_owner.h"

#include "REL/m628DLL/scene_thread.h"

#include "REL/framework/game_object_man.h"

#include "REL/framework/minigame_core.h"

#include "REL/framework/thread.h"

extern "C"
{
#include "game/audio.h"
}

extern "C"
{
#include "game/mg/actman.h"
}

#include <vector>

#include <algorithm>

#include <functional>
#include "REL/m628DLL/act_player.h"

#include "REL/m628DLL/board_positions.h"

#include "REL/m628DLL/range_record.h"

#include "REL/m628DLL/camera_owner.h"

u8 fn_1_11D2C(SceneThreadOwner *sceneState);

u8 fn_1_11E60(SceneThreadOwner *scene);

// Creates the scene and sequence timer and clears round state.
SceneThreadOwner::SceneThreadOwner()
    : MinigameCore(), ThreadEntry(0x10000), scene(new SceneLayer), sequenceHandle(new TimerOwner(0))
{
    RandomSeed(OSGetTick());
    lbl_1_bss_34.clear();
    this->complete = 0;
    this->activeCount = 0;
}

// Deletes the sequence timer and scene layer.
SceneThreadOwner::~SceneThreadOwner() {}

// Creates the camera, board tracker, players and scene effects.
void SceneThreadOwner::setupObjects(OMOBJMAN *)
{
    new CameraOwner;
    BoardPositions *activeSecond = new BoardPositions;
    SceneAnimations *scene = &MinigameSingleton<SceneAnimations>::getChecked();
    fn_1_10760(scene);
    fn_1_10BD8(scene);
    fn_1_10D34(scene);
    fn_1_12474(activeSecond);
}

// Advances the game thread, event queue, objects and collision tests.
void SceneThreadOwner::updateGame()
{
    resume(0);
    process_event_queue();
    updateGameObjects();
    fn_800856A8();
    fn_1_47FC();
}

// Runs the opening, timed round, finish and result sequences.
void SceneThreadOwner::run(void *)
{
    s32 musicHandle;
    s32 openingFrame;
    s32 frame;

    sendEvent(1, 0, 0.0f);
    MinigameCore::wipeIn();
    openingFrame = 0;
    while ((f32)openingFrame < (f32)(4.0 * 60.0))
    {
        suspend(0);
        openingFrame++;
    }
    musicHandle = HuAudBGMPlay(MSM_STREAM_DOOM_AND_GLOOM);
    sendEvent(1, 1, 0.0f);
    MinigameCore::showStart();
    while (MinigameCore::messageDone() == 0)
    {
        suspend(0);
    }
    sendEvent(1, 2, 0.0f);
    sequenceHandle.get()->setParameters(1800, 0, 0);
    sequenceHandle.get()->setMode(1);
    while (fn_1_11D2C(this) == 0)
    {
        suspend(0);
    }
    HuAudSStreamFadeOut(musicHandle, 100);
    sendEvent(1, 3, &activeCount, 0.0f);
    sequenceHandle.get()->start();
    MinigameCore::showFinish();
    while (fn_1_11E60(this) == 0)
    {
        suspend(0);
    }
    frame = 0;
    while (frame < secondsToFrames(2L))
    {
        suspend(0);
        frame++;
    }
    sendEvent(1, 4, &complete, 0.0f);
    HuAudJinglePlay(MSM_STREAM_WINNING);
    MinigameCore::showWinners();
    while (MinigameCore::messageDone() == 0)
    {
        suspend(0);
    }
    MinigameCore::requestExit();
    for (;;)
    {
        suspend(reinterpret_cast<void *>(-1));
    }
}

// Reports timeout or whether every player has locked in.
u8 fn_1_11D2C(SceneThreadOwner *sceneState)
{
    std::vector<GameObject *> objects;
    TimerOwner *timer;
    std::vector<GameObject *>::size_type index;
    u8 allComplete;

    timer = sceneState->sequenceHandle.pointer;
    if (timer->isDone() != 0)
    {
        return 1;
    }

    collectGameObjects(0x40, &objects);

    sceneState->activeCount = 0;
    allComplete = 1;
    for (index = 0; index < objects.size(); index++)
    {
        ActPlayer *object = static_cast<ActPlayer *>(objects[index]);
        if (object->isLocked() != 1)
        {
            allComplete = 0;
            sceneState->activeCount = sceneState->activeCount + 1;
        }
    }

    if (allComplete == 1)
    {
        sceneState->complete = 1;
        return 1;
    }

    return 0;
}

// Reports whether every player has finished its result animation.
u8 fn_1_11E60(SceneThreadOwner *scene)
{
    std::vector<GameObject *> list;
    std::vector<GameObject *>::size_type index;
    (void)scene;

    collectGameObjects(0x40, &list);
    for (index = 0; index < list.size(); index++)
    {
        ActPlayer *object = static_cast<ActPlayer *>(list[index]);
        if (!object->finishComplete)
        {
            return 0;
        }
    }
    return 1;
}

// Leaves final cleanup to the scene owners.
void SceneThreadOwner::finishGame() {}
