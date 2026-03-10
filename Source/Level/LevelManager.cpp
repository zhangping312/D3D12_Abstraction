//***************************************************************************************
// LevelManager.cpp
//***************************************************************************************

#include "Level/LevelManager.hpp"
#include "Core/Application.hpp"
#include <iostream>

namespace Framework
{
    bool LevelManager::LoadLevel(const std::string& name, Application* app)
    {
        // Find the level in registered levels
        for (size_t i = 0; i < m_RegisteredLevels.size(); ++i)
        {
            if (m_RegisteredLevels[i].Name == name)
            {
                // Unload current level if any
                UnloadActiveLevel();

                // Create and load new level
                m_ActiveLevel = m_RegisteredLevels[i].Factory();
                m_App = app;
                m_CurrentLevelIndex = i;
                
                if (m_ActiveLevel)
                {
                    m_ActiveLevel->OnLoad(app);
                    return true;
                }
            }
        }
        return false;
    }

    bool LevelManager::LoadLevelByIndex(size_t index)
    {
        if (index >= m_RegisteredLevels.size() || !m_App)
            return false;

        std::cout << "[LevelManager] Switching to level " << index << ": " 
                  << m_RegisteredLevels[index].Name << std::endl;

        try
        {
            std::cout << "[LevelManager] Step 1: FlushCommandQueue..." << std::endl;
            m_App->FlushCommandQueue();

            std::cout << "[LevelManager] Step 2: UnloadActiveLevel..." << std::endl;
            UnloadActiveLevel();

            // Note: Don't reset command allocator here - let the new level's 
            // OnLoad or first Render handle it

            std::cout << "[LevelManager] Step 3: Create new level..." << std::endl;
            m_ActiveLevel = m_RegisteredLevels[index].Factory();
            m_CurrentLevelIndex = index;
            
            if (m_ActiveLevel)
            {
                std::cout << "[LevelManager] Step 4: OnLoad..." << std::endl;
                m_ActiveLevel->OnLoad(m_App);
                
                std::cout << "[LevelManager] Step 5: OnResize..." << std::endl;
                m_ActiveLevel->OnResize(m_App->GetClientWidth(), m_App->GetClientHeight());
                
                // Flush again after level initialization to ensure all init commands are done
                std::cout << "[LevelManager] Step 6: Final FlushCommandQueue..." << std::endl;
                m_App->FlushCommandQueue();
                
                std::cout << "[LevelManager] Level switch complete!" << std::endl;
                return true;
            }
        }
        catch (DxException& e)
        {
            std::wcerr << L"[LevelManager] DxException: " << e.ToString() << std::endl;
            MessageBox(nullptr, e.ToString().c_str(), L"Level Switch Error", MB_OK);
            return false;
        }
        catch (std::exception& e)
        {
            std::cerr << "[LevelManager] Exception: " << e.what() << std::endl;
            MessageBoxA(nullptr, e.what(), "Level Switch Error", MB_OK);
            return false;
        }
        catch (...)
        {
            std::cerr << "[LevelManager] Unknown exception!" << std::endl;
            MessageBoxA(nullptr, "Unknown exception during level switch", "Level Switch Error", MB_OK);
            return false;
        }
        return false;
    }

    bool LevelManager::NextLevel()
    {
        if (m_RegisteredLevels.empty())
            return false;

        size_t nextIndex = (m_CurrentLevelIndex + 1) % m_RegisteredLevels.size();
        return LoadLevelByIndex(nextIndex);
    }

    bool LevelManager::PrevLevel()
    {
        if (m_RegisteredLevels.empty())
            return false;

        size_t prevIndex = (m_CurrentLevelIndex == 0) 
            ? m_RegisteredLevels.size() - 1 
            : m_CurrentLevelIndex - 1;
        return LoadLevelByIndex(prevIndex);
    }

    void LevelManager::UnloadLevel(const std::string& name)
    {
        if (m_ActiveLevel && m_ActiveLevel->GetName() == name)
        {
            UnloadActiveLevel();
        }
    }

    void LevelManager::UnloadActiveLevel()
    {
        if (m_ActiveLevel)
        {
            m_ActiveLevel->OnUnload();
            m_ActiveLevel.reset();
        }
    }

    void LevelManager::UnloadAllLevels()
    {
        UnloadActiveLevel();
    }

    void LevelManager::ProcessPendingLevelChange()
    {
        if (m_PendingLevelChange == 1)
        {
            m_PendingLevelChange = 0;
            NextLevel();
        }
        else if (m_PendingLevelChange == -1)
        {
            m_PendingLevelChange = 0;
            PrevLevel();
        }
    }

} // namespace Framework
