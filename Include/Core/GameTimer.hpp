//***************************************************************************************
// GameTimer.hpp
// 
// High-precision game timer for frame timing and delta time calculations.
//***************************************************************************************

#pragma once

#include "Prerequisites.hpp"

namespace Framework
{
    class GameTimer
    {
    public:
        GameTimer();
        
        FW_NONCOPYABLE(GameTimer)
        FW_DEFAULT_MOVABLE(GameTimer)
        ~GameTimer() = default;

        // Returns the total time elapsed since Reset() was called, NOT counting any
        // time when the clock is stopped.
        float TotalTime() const; // in seconds

        // Returns the time elapsed between frames.
        float DeltaTime() const; // in seconds

        void Reset();   // Call before message loop.
        void Start();   // Call when unpaused.
        void Stop();    // Call when paused.
        void Tick();    // Call every frame.

        bool IsStopped() const { return m_Stopped; }

    private:
        double m_SecondsPerCount = 0.0;
        double m_DeltaTime       = -1.0;

        int64  m_BaseTime     = 0;
        int64  m_PausedTime   = 0;
        int64  m_StopTime     = 0;
        int64  m_PrevTime     = 0;
        int64  m_CurrTime     = 0;

        bool   m_Stopped      = false;
    };

} // namespace Framework
