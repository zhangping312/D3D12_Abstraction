//***************************************************************************************
// LevelSelector.cpp
//***************************************************************************************

#include "GUI/LevelSelector.hpp"
#include "Core/Application.hpp"
#include "Level/LevelManager.hpp"

namespace Framework
{
    void LevelSelector::Initialize(Application* app)
    {
        m_App = app;
        m_SelectedIndex = -1;
    }

    void LevelSelector::Shutdown()
    {
        m_App = nullptr;
    }

    void LevelSelector::Update()
    {
#ifdef HAS_IMGUI
        if (m_SelectedIndex >= 0)
        {
            auto& levels = LevelManager::Instance().GetRegisteredLevels();
            if (m_SelectedIndex < static_cast<int32>(levels.size()))
            {
                const auto& levelInfo = levels[m_SelectedIndex];
                
                // Unload current and load selected level
                LevelManager::Instance().UnloadActiveLevel();
                LevelManager::Instance().LoadLevel(levelInfo.Name, m_App);
            }shan
            m_SelectedIndex = -1;
        }
#endif
    }

    void LevelSelector::Render()
    {
#ifdef HAS_IMGUI
        if (!m_IsVisible) return;

        RenderLevelList();
        RenderFPSCounter();

        // Render active level's GUI
        Level* activeLevel = LevelManager::Instance().GetActiveLevel();
        if (activeLevel)
        {
            activeLevel->OnGUI();
        }
#endif
    }

    void LevelSelector::RenderLevelList()
    {
#ifdef HAS_IMGUI
        ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(350, 400), ImGuiCond_FirstUseEver);
        
        ImGui::Begin("Level Selector", &m_IsVisible);
        
        ImGui::Text("Select a level to load:");
        ImGui::Separator();

        auto& levels = LevelManager::Instance().GetRegisteredLevels();
        Level* activeLevel = LevelManager::Instance().GetActiveLevel();
        std::string activeName = activeLevel ? activeLevel->GetName() : "";

        for (size_t i = 0; i < levels.size(); ++i)
        {
            const auto& levelInfo = levels[i];
            bool isActive = (levelInfo.Name == activeName);

            // Highlight active level
            if (isActive)
            {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.2f, 0.6f, 0.2f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.3f, 0.7f, 0.3f, 1.0f));
            }

            if (ImGui::Button(levelInfo.Name.c_str(), ImVec2(-1, 0)))
            {
                if (!isActive)
                {
                    m_SelectedIndex = static_cast<int32>(i);
                }
            }

            if (isActive)
            {
                ImGui::PopStyleColor(2);
            }

            // Show description tooltip
            if (!levelInfo.Description.empty() && ImGui::IsItemHovered())
            {
                ImGui::SetTooltip("%s", levelInfo.Description.c_str());
            }
        }

        ImGui::Separator();
        ImGui::Text("Press ESC to quit");
        ImGui::Text("Press TAB to toggle this menu");

        ImGui::End();
#endif
    }

    void LevelSelector::RenderFPSCounter()
    {
#ifdef HAS_IMGUI
        // FPS counter in top-right corner
        ImGuiIO& io = ImGui::GetIO();
        ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - 150, 10), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(140, 50), ImGuiCond_Always);
        
        ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | 
                                  ImGuiWindowFlags_NoBackground |
                                  ImGuiWindowFlags_NoInputs;
        
        ImGui::Begin("FPS", nullptr, flags);
        ImGui::Text("FPS: %.1f", io.Framerate);
        ImGui::Text("ms/frame: %.3f", 1000.0f / io.Framerate);
        ImGui::End();
#endif
    }

} // namespace Framework
