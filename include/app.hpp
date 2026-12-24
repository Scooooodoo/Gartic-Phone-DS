#pragma once
#include "radio.hpp"
#include "ui.hpp"
#ifndef GARTIC_GUEST
#include "mii_storage.hpp"
#include "mii_editor.hpp"
#include "mii_renderer.hpp"
#include "drawing_storage.hpp"
#include <memory>
#endif

namespace gp {
class App {
public:
    Screen top, bottom;
    void initialize(bool guest,const GuestBoot* boot=nullptr);
    // Returns whether the framebuffers changed and need copying to VRAM.
    bool frame(uint32_t now, uint32_t down, uint32_t held, uint32_t up, int touchX, int touchY,bool drawFrame=true);
#ifndef GARTIC_GUEST
    bool servicingDownload()const{return page_==Page::DownloadTransfer && radio_.mode==Radio::Mode::Downloading;}
    // Main-thread service between UI/input frames; never an IRQ callback.
    void serviceDownload(uint32_t now){if(servicingDownload())radio_.tick(now);}
    bool editingMii()const{return page_==Page::AvatarEditor || page_==Page::AvatarGender || page_==Page::WiiReceived;}
    bool inMiiSection()const{return !guest_ && (page_==Page::AvatarMenu || page_==Page::AvatarGender || page_==Page::AvatarEditor || page_==Page::Presets || page_==Page::WiiScan || page_==Page::WiiReceive || page_==Page::WiiReceived);}
#endif
private:
    enum class Page { Home, Modes, Help, Local, Search, Linking, Game, Settings, DownloadSetup, DownloadTransfer, Name, AvatarMenu, AvatarGender, AvatarEditor, Presets, PracticeText=16, PracticeDraw, PracticeResult, WiiScan=20, WiiReceive, WiiReceived, GuestReconnect, SavedDrawings } page_ = Page::Home;
    Radio radio_;
    GuestBoot guestBoot_{};
    uint32_t downloadNonce_=0;
    bool finishingDownload_=false;
    bool downloadRoomAvailable_=false;
    unsigned downloadPlayers_=2,expectedDownloadGuests_=0;
    bool guestRetrying_=false,guestJoined_=false;
    uint32_t guestRetryAt_=0;
    Session session_;
    Canvas canvas_;
    PackedImage packed_{};
    MiiPhoto photo_;
    struct LobbyHead {uint32_t id=0;PhotoRegion region{};};
    LobbyHead lobbyHeads_[MAX_PLAYERS]{};
    int preset_=0;
#ifndef GARTIC_GUEST
    // Only visible download state belongs here. Packet/reply counters must
    // keep advancing without causing an expensive identical screen redraw.
    struct DownloadView {
        uint8_t target=0,connected=0,completed=0,progress=0,flags=0,mode=0;
        uint8_t known[MAX_PLAYERS-1]{},stage[MAX_PLAYERS-1]{},percent[MAX_PLAYERS-1]{},final[MAX_PLAYERS-1]{};
        char error[81]{};
    } downloadView_{};
    bool downloadViewValid_=false;
    bool downloadViewChanged();
    Avatar avatar_=presetAvatar(0),avatarDraft_=presetAvatar(0);
    MiiPhoto draftPhoto_;
    std::unique_ptr<MiiHead> draftHead_;
    MiiStorage miiStorage_;
    MiiEditor miiEditor_;
    DrawingStorage drawingStorage_;
    bool galleryPlaying_=false;
    uint32_t galleryFrameAt_=0;
    bool resultsMenu_=false,resultShownImage_=false;
    uint8_t resultsMenuFocus_=0,resultShownChain_=0,resultShownFrame_=0;
    uint16_t resultShownMatch_=0;
    uint32_t resultNoticeAt_=0;
    bool handleResultsMenu(uint32_t down);
    void renderResultsMenu();
    void updateResultSave();
    void saveResultDrawings();
    void openDrawingGallery();
    void handleDrawingGallery(uint32_t down);
    void updateDrawingGallery();
    void renderDrawingGallery();
    bool miiExitDialog_=false;
    uint8_t miiExitChoice_=0;
    bool wiiLinkAcknowledged_=false;
    char wiiPeerName_[NAME_LIMIT+1]{};
    void startWiiImport();
    void cancelWiiImport();
    void renderWiiImport();
    bool profileDirty_=true,profilePreviewReady_=false;
    void updateMiiPreview();
    void saveMii();
    void leaveMiiEditor();
    void handleMiiExit(uint32_t down);
    void renderMiiExit();
#endif
    bool guestProfileReady_=false,leaving_=false;
    uint32_t leaveAt_=0;
    char name_[NAME_LIMIT + 1] = "Player";
    char input_[TEXT_LIMIT + 1]{}, practicePrompt_[TEXT_LIMIT + 1]{}, notice_[81]{};
    uint32_t now_ = 0, serial_ = 0;
    int selected_ = 0, keyFocus_ = 0, color_ = 1, widthIndex_ = 1;
    int touchX_ = 0, touchY_ = 0, startX_ = 0, startY_ = 0, oldX_ = 0, oldY_ = 0;
    bool guest_ = false, guestRoom_ = false, clientStarted_ = false;
    bool click_ = false, stroke_ = false, pointValid_ = false, clearDialog_ = false, shifted_ = false, symbols_ = false, pendingSubmit_ = false;
    bool drawingTools_=false,erasing_=false,drawExitDialog_=false,drawingConfirm_=false;
    bool chatOpen_=false,chatCompose_=false;
    uint8_t chatUnread_=0,chatLayoutCount_=0;
    int chatScroll_=0,chatHeight_=0,chatDragY_=0,chatGrabY_=0;
    bool chatDragging_=false,chatBarDrag_=false;
    uint16_t chatHeights_[CHAT_HISTORY]{};
    uint32_t chatLayoutIds_[CHAT_HISTORY]{};
    uint32_t chatLayoutSerial_=0;
    uint32_t chatSeen_=0,chatToast_=0,chatToastAt_=0;
    uint32_t chatPressId_=0,chatPressAt_=0,chatReactionId_=0;
    int chatPressX_=0,chatPressY_=0,chatReactionY_=0;
    uint8_t chatReactionFocus_=0;
    bool chatReactionAwaitRelease_=false;
    char chatDraft_[CHAT_LIMIT+1]{};
    void updateChat();
    bool handleChat(uint32_t down,uint32_t held=0,uint32_t up=0);
    void refreshChatLayout();
    int chatMaxScroll()const;
    uint32_t chatMessageAt(int x,int y)const;
    int chatMessageTop(uint32_t id)const;
    void chooseChatReaction(unsigned index);
    void renderChat();
    bool guestSignalHeader()const;
    void renderGuestSignal();
    bool modeChoicePopup_=false;
    uint8_t modeChoiceFocus_=0,modeFocus_=0;
    // Compare small, visible values, never the large canvas or framebuffer.
    // Input can be serviced without drawing; retain that invalidation until
    // the next displayed frame.
    struct RenderView {
        uint32_t values[128]{};
        char name[NAME_LIMIT+1]{},notice[81]{},input[TEXT_LIMIT+1]{},draft[CHAT_LIMIT+1]{},error[81]{};
        char rooms[4][NAME_LIMIT+1]{};
        bool operator==(const RenderView& other)const{
            return !std::memcmp(values,other.values,sizeof(values)) && !std::memcmp(name,other.name,sizeof(name)) &&
                !std::memcmp(notice,other.notice,sizeof(notice)) && !std::memcmp(input,other.input,sizeof(input)) &&
                !std::memcmp(draft,other.draft,sizeof(draft)) && !std::memcmp(error,other.error,sizeof(error)) &&
                !std::memcmp(rooms,other.rooms,sizeof(rooms));
        }
    } renderedView_{};
    bool renderedViewValid_=false,renderPending_=true;
    RenderView renderView()const;
    bool hit(int x, int y, int w, int h) const;
    void home();
    void editName();
    void selectPreset();
    void renderProfile();
    void handleProfile(uint32_t down,uint32_t held);
    void startHost(bool guestRoom,bool reopen=false);
    void startScan(bool guestRoom);
    bool waitingForDownloadedGuests() const;
    unsigned downloadedGuests()const;
    void handle(uint32_t down, uint32_t held, uint32_t up);
    void handleKeyboard(uint32_t down, bool nameEdit = false);
    void drawKeyboard(bool nameEdit = false);
    void finishText(bool nameEdit);
    void drawingInput(uint32_t down, uint32_t held, uint32_t up);
    void drawCanvasTools();
    void drawDrawingHeader(bool practice);
    void submit();
    void render();
    void renderGame();
    void renderLobby();
    void renderSettings();
#ifndef GARTIC_GUEST
    void renderConnectionHelp();
#endif
    void renderCache();
    void handleModeChoice(uint32_t down);
    void handleModeSelection(uint32_t down);
    void renderModeChoice();
    void renderModeSelection();
    void renderModeLoading();
};
} // namespace gp

