//
// Created by Roman on 3/26/2024.
//

#pragma once

#include "Core/Args.h"
#include "Core/DataWriter.h"
#include "nsLib/FilePath.h"
#include "input/ISoftInput.h"
#include "input/IGamepads.h"

class Platform {
public:
    struct DisplayMode {
        int width, height;
        int frequency;
        int bits;
        bool fullscreenAvailable = true;
    };

    typedef void (*ProcAddr)();

    typedef std::vector<DisplayMode>    tDisplayModesList;
    virtual ~Platform() = default;

    //App
    virtual bool Init() = 0;
    virtual void Release() = 0;
    virtual const nsArgs &GetArgs() = 0;
    virtual bool IsMobile() = 0;
    // Returns true when a ready ad is dispatched for immediate presentation.
    // A miss can start loading for a future request.
    virtual bool ShowInterstitialAd() { return false; }
    virtual const char* GetDomainName() = 0;

    //Input
    virtual void GetCursorPos(int &x, int &y) = 0;
    virtual void SetCursorPos(int x, int y) = 0;
    virtual void ShowCursor(bool show) = 0;
    virtual bool IsKeyPressed(int key) = 0;
    virtual const char* GetKeyName(int key) = 0;
    virtual ISoftInput* GetSoftInput() = 0;
    // Non-owning; nullptr means no provider is currently available.
    virtual IGamepads* GetGamepadsProvider() = 0;

    //Time
    virtual unsigned int GetTime() = 0;

    //Window system
    virtual void MessagePopup(const char *caption, const char *message) = 0;
    virtual void Minimize() = 0;
    virtual void SetAppTitle(const char *text) = 0;
    virtual void GetClientSize(int &width, int &height) = 0;
    virtual void* GetWindowHandler() = 0;
    virtual void OpenUrl(const char *url) = 0;

    //Display modes
    virtual void GetDisplayModes(tDisplayModesList &modes) = 0;
    virtual bool ApplyDisplayMode(int width, int height, bool fullScreen, int bits = 0, int frequency = 0) = 0;

    //File system
    virtual IDataReader* FileRead(const char *fileName) = 0;
    virtual bool FolderListing(const nsFilePath &folder, nsFilePath::tList &result) = 0;
    virtual IDataWriter* InternalWrite(const char *fileName) = 0;
    virtual IDataReader* InternalRead(const char *fileName) = 0;
    virtual nsFilePath GetInternalPath(const char *fileName) { return nsFilePath(fileName); }
    virtual nsFilePath GetUserFolderPath() const { return nsFilePath("."); }
    virtual void ConfigureInternalStorage(const nsFilePath &root) {}

    //Renderer
    virtual ProcAddr GetProcAddr(const char *name) = 0;
    virtual void SwapBuffers() = 0;
};

Platform *App_GetPlatform();
