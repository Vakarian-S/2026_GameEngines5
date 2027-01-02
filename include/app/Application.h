#pragma once
#include "core/time/FixedStep.h"
#include "core/time/FrameCap.h"
#include "core/time/FrameTimeStats.h"
#include "core/InputState.h"
#include "core/SceneManager.h"
#include "core/time/Timer.h"
#include "core/Window.h"
#include "utils/Arena.h"
#include "utils/ArenaResource.h"
#include "vulkan/VulkanRenderer.h"
#include "net/NetworkLibrary.h"

#include <optional>

class Resources;
union SDL_Event;

class Application
{
public:
    /**
    * Opens the window, starts Vulkan, then starts the scene picked on the command line.
    * @param argc the argument count from main
    * @param argv the arguments from main. argv[1], when given, is a row in the scene table
    */
    Application(int argc, char* argv[]);

    /* Owns the window, the renderer and the running scene, so no copies or moves */
    Application(const Application&) = delete;
    Application& operator=(const Application&) = delete;
    Application(Application&&) = delete;
    Application& operator=(Application&&) = delete;

    /**
     * Runs the whole application
     */
    void Run();

private:
    /**
     * Starts GNS for a client only. As the first member it is destroyed after every other member, so no
     * World outlives it, even though the constructor body fills it
     */
    std::optional<NET::NetworkLibrary> networkLibrary;
    /** The command line's network part. Built before sceneManager, which takes a copy */
    NetworkSettings networkSettings;
    /** Window class that holds the surface */
    Window window;
    /** Vulkan renderer used to present the graphics */
    VulkanRenderer renderer;
    /** Class that manages all scenes and scene switching. */
    SceneManager sceneManager;
    /** Measures each frame's time step, and how long to sleep to hold 60 frames per second */
    Timer timer;
    /** Limits the frames per second when set */
    FrameCap frameCap;
    /** Sums the frame times once a second, for the window title and the console line */
    FrameTimeStats frameTimeStats;
    /** Manages the time steps between frames */
    FixedStep fixedStep;
    /** Counts tick in the server ran so far */
    std::uint64_t tickCount = 0;
    /** Scratch memory for one frame. Run resets it at the top of every frame */
    Arena frameArena;
    /** Whether the frame arena overflow warning has printed. It prints once per run */
    bool frameArenaWarned = false;
    /** Whether grid and axes are drawn on the current scene */
    bool showWorldReference = false;
    /** Whether to use Snapshot Interpolation for Clients when rendering. */
    bool isSnapshotInterpolationEnabled = true;
    /** How many line vertices the last frame held. The next frame reserves that many. Starts at 512, so the first frame reserves too */
    std::size_t lastDebugLineCount = 512;
    /** How many skin matrices the last frame held. The next frame reserves that many */
    std::size_t lastSkinMatrixCount = 0;
    /** Hands frameArena to the draw list as a std::pmr memory resource */
    ArenaResource frameMemory;
    /** Struct that holds the state of user input */
    InputState inputState;

    /** Handles every waiting event, then reads the keys, the mouse and the window size into inputState */
    void ReadInput();

    /**
     * Puts the frame times of the last second in the window title and on the console.
     * @param resources the running scene's resources. A client's hold the connection, which gives the ping
     */
    void ReportFrameTimes(Resources& resources);

    /**
    * Sends one event where it belongs. F1 to F4 request a scene switch, and every other event goes to the scene.
    * @param event the event SDL returned
    */
    void HandleEvent(const SDL_Event& event);

    /**
     * Return the next available Present Mode for graphics
     * @param current Current Present Mode
     * @return The next available present mode, or the same mode provided if no other candidates are available
     */
    PresentMode NextPresentMode(PresentMode current) const;

    /* =============== Frame Cap =============== */
    /** The frame cap steps Ctrl+L cycles through. Two of them depend on the screen's refresh rate */
    enum class FrameCapStep { Off, Fps30, Fps60, Fps100, HalfRefresh, RefreshMinus3, Count };

    /** The frame cap step in use */
    FrameCapStep frameCapStep = FrameCapStep::Off;
    /** Moves to the next frame cap step, sets the frame cap, and prints it */
    void CycleFrameCap();
};
