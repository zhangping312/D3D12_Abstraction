//***************************************************************************************
// Level.hpp
// 
// Base class for all levels/scenes in the framework.
// Each chapter demo is implemented as a Level subclass.
//***************************************************************************************

#pragma once

#include "Core/Prerequisites.hpp"
#include "Core/GameTimer.hpp"

namespace Framework
{
    // Forward declarations
    class Application;

    //=============================================================================
    // Level - Abstract base class for all levels/scenes
    //=============================================================================
    class Level
    {
    public:
        Level() = default;
        virtual ~Level() = default;

        FW_NONCOPYABLE(Level)
        FW_DEFAULT_MOVABLE(Level)

        //-------------------------------------------------------------------------
        // Lifecycle Methods
        //-------------------------------------------------------------------------
        
        // Called when the level is loaded
        virtual void OnLoad(Application* app) { m_App = app; }
        
        // Called when the level is unloaded
        virtual void OnUnload() { m_App = nullptr; }
        
        // Called when the window is resized
        virtual void OnResize(uint32 width, uint32 height) {}

        //-------------------------------------------------------------------------
        // Frame Methods
        //-------------------------------------------------------------------------
        
        // Update logic
        virtual void Update(const GameTimer& timer) = 0;
        
        // Render the level
        virtual void Render(const GameTimer& timer) = 0;

        // GUI rendering (called after main render if ImGui is available)
        virtual void OnGUI() {}

        //-------------------------------------------------------------------------
        // Input Handling
        //-------------------------------------------------------------------------
        virtual void OnMouseDown(WPARAM btnState, int x, int y) {}
        virtual void OnMouseUp(WPARAM btnState, int x, int y) {}
        virtual void OnMouseMove(WPARAM btnState, int x, int y) {}
        virtual void OnKeyDown(WPARAM key) {}
        virtual void OnKeyUp(WPARAM key) {}

        //-------------------------------------------------------------------------
        // Level Information
        //-------------------------------------------------------------------------
        virtual const char* GetName() const = 0;
        virtual const char* GetDescription() const { return ""; }

    protected:
        Application* m_App = nullptr;
    };

    //=============================================================================
    // Level Registration Macro
    //=============================================================================
    #define LEVEL_CLASS_TYPE(ClassName)                                     \
        static constexpr const char* StaticName() { return #ClassName; }    \
        virtual const char* GetName() const override { return StaticName(); }

} // namespace Framework
