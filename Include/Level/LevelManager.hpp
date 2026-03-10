//***************************************************************************************
// LevelManager.hpp
// 
// Manages level registration, loading, and unloading.
//***************************************************************************************

#pragma once

#include "Level.hpp"
#include <functional>

namespace Framework
{
    //=============================================================================
    // LevelFactory - Creates Level instances
    //=============================================================================
    using LevelFactory = std::function<UniquePtr<Level>()>;

    //=============================================================================
    // LevelInfo - Information about a registered level
    //=============================================================================
    struct LevelInfo
    {
        std::string  Name;
        std::string  Description;
        LevelFactory Factory;
    };

    //=============================================================================
    // LevelManager - Singleton manager for all levels
    //=============================================================================
    class LevelManager
    {
    public:
        static LevelManager& Instance()
        {
            static LevelManager instance;
            return instance;
        }

        //-------------------------------------------------------------------------
        // Level Registration
        //-------------------------------------------------------------------------
        template<typename T>
        void RegisterLevel()
        {
            static_assert(std::is_base_of_v<Level, T>, 
                "T must derive from Level");

            LevelInfo info;
            info.Name        = T::StaticName();
            info.Description = "";
            info.Factory     = []() -> UniquePtr<Level> { 
                return MakeUnique<T>(); 
            };
            
            m_RegisteredLevels.push_back(std::move(info));
        }

        template<typename T>
        void RegisterLevel(const std::string& description)
        {
            static_assert(std::is_base_of_v<Level, T>, 
                "T must derive from Level");

            LevelInfo info;
            info.Name        = T::StaticName();
            info.Description = description;
            info.Factory     = []() -> UniquePtr<Level> { 
                return MakeUnique<T>(); 
            };
            
            m_RegisteredLevels.push_back(std::move(info));
        }

        //-------------------------------------------------------------------------
        // Level Management
        //-------------------------------------------------------------------------
        bool LoadLevel(const std::string& name, Application* app);
        bool LoadLevelByIndex(size_t index);
        void UnloadLevel(const std::string& name);
        void UnloadActiveLevel();
        void UnloadAllLevels();

        // Level Navigation
        bool NextLevel();
        bool PrevLevel();
        
        // Deferred level switching (call from message handlers)
        void RequestNextLevel() { m_PendingLevelChange = 1; }
        void RequestPrevLevel() { m_PendingLevelChange = -1; }
        void ProcessPendingLevelChange();

        //-------------------------------------------------------------------------
        // Queries
        //-------------------------------------------------------------------------
        Level* GetActiveLevel() const { return m_ActiveLevel.get(); }
        
        const std::vector<LevelInfo>& GetRegisteredLevels() const 
        { 
            return m_RegisteredLevels; 
        }

        bool IsActive(const std::string& name) const
        {
            return m_ActiveLevel && m_ActiveLevel->GetName() == name;
        }

        size_t GetLevelCount() const { return m_RegisteredLevels.size(); }
        size_t GetCurrentLevelIndex() const { return m_CurrentLevelIndex; }

    private:
        LevelManager() = default;
        ~LevelManager() = default;

        FW_NONCOPYABLE(LevelManager)

        std::vector<LevelInfo> m_RegisteredLevels;
        UniquePtr<Level>       m_ActiveLevel;
        Application*           m_App = nullptr;
        size_t                 m_CurrentLevelIndex = 0;
        int                    m_PendingLevelChange = 0;  // -1 = prev, 0 = none, 1 = next
    };

} // namespace Framework
