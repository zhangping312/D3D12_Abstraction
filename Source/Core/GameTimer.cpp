//***************************************************************************************
// GameTimer.cpp
//***************************************************************************************

#include "Core/GameTimer.hpp"

namespace Framework
{
    GameTimer::GameTimer()
    {
        int64 countsPerSec;
        QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&countsPerSec));
        m_SecondsPerCount = 1.0 / static_cast<double>(countsPerSec);
    }

    float GameTimer::TotalTime() const
    {
        // If we are stopped, do not count the time that has passed since we stopped.
        // Moreover, if we previously already had a pause, the distance 
        // mStopTime - mBaseTime includes paused time, which we do not want to count.
        // To correct this, we can subtract the paused time from mStopTime:  
        //
        //                     |<--paused time-->|
        // ----*---------------*-----------------*------------*------------*------> time
        //  mBaseTime       mStopTime        startTime     mStopTime    mCurrTime

        if (m_Stopped)
        {
            return static_cast<float>(
                ((m_StopTime - m_PausedTime) - m_BaseTime) * m_SecondsPerCount);
        }
        // The distance mCurrTime - mBaseTime includes paused time,
        // which we do not want to count.  To correct this, we can subtract 
        // the paused time from mCurrTime:  
        //
        //  (mCurrTime - mPausedTime) - mBaseTime 
        //
        //                     |<--paused time-->|
        // ----*---------------*-----------------*------------*------> time
        //  mBaseTime       mStopTime        startTime     mCurrTime
        else
        {
            return static_cast<float>(
                ((m_CurrTime - m_PausedTime) - m_BaseTime) * m_SecondsPerCount);
        }
    }

    float GameTimer::DeltaTime() const
    {
        return static_cast<float>(m_DeltaTime);
    }

    void GameTimer::Reset()
    {
        int64 currTime;
        QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&currTime));

        m_BaseTime = currTime;
        m_PrevTime = currTime;
        m_StopTime = 0;
        m_Stopped  = false;
    }

    void GameTimer::Start()
    {
        int64 startTime;
        QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&startTime));

        // Accumulate the time elapsed between stop and start pairs.
        //
        //                     |<-------d------->|
        // ----*---------------*-----------------*------------> time
        //  mBaseTime       mStopTime        startTime     

        if (m_Stopped)
        {
            m_PausedTime += (startTime - m_StopTime);
            m_PrevTime = startTime;
            m_StopTime = 0;
            m_Stopped  = false;
        }
    }

    void GameTimer::Stop()
    {
        if (!m_Stopped)
        {
            int64 currTime;
            QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&currTime));

            m_StopTime = currTime;
            m_Stopped  = true;
        }
    }

    void GameTimer::Tick()
    {
        if (m_Stopped)
        {
            m_DeltaTime = 0.0;
            return;
        }

        int64 currTime;
        QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&currTime));
        m_CurrTime = currTime;

        // Time difference between this frame and the previous.
        m_DeltaTime = (m_CurrTime - m_PrevTime) * m_SecondsPerCount;

        // Prepare for next frame.
        m_PrevTime = m_CurrTime;

        // Force nonnegative.  The DXSDK's CDXUTTimer mentions that if the 
        // processor goes into a power save mode or we get shuffled to another
        // processor, then mDeltaTime can be negative.
        if (m_DeltaTime < 0.0)
        {
            m_DeltaTime = 0.0;
        }
    }

} // namespace Framework
