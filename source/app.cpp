#include "app.hpp"
#include "keyboard.hpp"
#include "drawing_ui.hpp"
#include "mii_native.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace gp {
namespace {
void durationLabel(char* out, size_t size, uint16_t seconds) {
    if (seconds) std::snprintf(out,size,"%u sec",unsigned(seconds));
    else std::snprintf(out,size,"Untimed");
}
struct RevealLayout {
    drawingui::Rect play,previous,next,back;
    int firstRow,rowStep;
};
constexpr RevealLayout revealLayout(bool animation){
    return animation?RevealLayout{{12,162,110,22},{12,132,110,24},{134,132,110,24},{134,162,110,22},34,14}
        :RevealLayout{{0,0,0,0},{12,132,110,24},{134,132,110,24},{16,162,224,22},34,14};
}
}
void App::initialize(bool guest,const GuestBoot* boot) {
    renderedViewValid_=false;renderPending_=true;
#ifndef GARTIC_GUEST
    downloadViewValid_=false;
#endif
    if(boot && boot->valid){guestBoot_=*boot;radio_.bindGuest(*boot);}
    guest_ = guest; session_.attach(&radio_, Radio::send);
    session_.transport.setPacketBudget(1); // Avoid bursts into the native radio queue.
    unsigned n = std::min(unsigned(PersonalData->nameLen), unsigned(NAME_LIMIT));
    if (n) { for (unsigned i = 0; i < n; ++i) name_[i] = PersonalData->name[i] >= 32 && PersonalData->name[i] <= 126 ? char(PersonalData->name[i]) : '?'; name_[n] = 0; }
#ifdef GARTIC_GUEST
    guest_=true;
#endif
    photo_=presetPhoto(0);
#ifndef GARTIC_GUEST
    if(!guest_){avatar_=presetAvatar(0);miiStorage_.mount();miiStorage_.load(avatar_,photo_);}
#endif
    guestProfileReady_=false;leaving_=false;
    if(guest_)editName();else {page_=Page::Home;selected_=0;}
    render();
    renderGuestSignal();
}
bool App::hit(int x, int y, int w, int h) const { return click_ && inside(touchX_,touchY_,x,y,w,h) && inside(startX_,startY_,x,y,w,h); }
void App::home() {
#ifndef GARTIC_GUEST
#ifdef __NDS__
    endNativeMiiPreview();
#endif
    draftHead_.reset();
    miiExitDialog_=false;
    drawingStorage_.cancel();resultsMenu_=resultShownImage_=false;resultNoticeAt_=0;
#endif
    radio_.stop(); session_.close(); page_ = guest_?(guestBoot_.valid&&guestProfileReady_?Page::GuestReconnect:Page::Presets):Page::Home; selected_ = guest_?preset_:0;
    expectedDownloadGuests_=0;finishingDownload_=guestRetrying_=guestJoined_=clientStarted_=false;
    clearDialog_ = pendingSubmit_ = stroke_ = pointValid_ = leaving_ = false; notice_[0] = 0;
    drawingTools_=drawExitDialog_=drawingConfirm_=false;
    modeChoicePopup_=false;chatOpen_=chatCompose_=chatDragging_=false;chatUnread_=0;chatScroll_=chatHeight_=0;chatLayoutSerial_=chatLayoutCount_=0;chatSeen_=chatToast_=0;chatDraft_[0]=0;
    chatPressId_=chatReactionId_=0;chatReactionAwaitRelease_=false;
}
void App::editName(){page_=Page::Name;std::strcpy(input_,name_);shifted_=symbols_=false;keyFocus_=0;notice_[0]=0;}
void App::selectPreset(){page_=Page::Presets;selected_=preset_;notice_[0]=0;}
void App::startHost(bool guestRoom,bool reopen) {
    if(guest_)return;
    session_.setPhoto(photo_);
    const unsigned completed=radio_.downloader.completed();
    guestRoom_ = guestRoom; clientStarted_ = false;
    if (!radio_.hostMode(name_, guestRoom, now_)) { std::snprintf(notice_,sizeof(notice_),"%s",radio_.error); return; }
    uint32_t seed = uint32_t(std::rand()) ^ (now_ * 2654435761u) ^ uint32_t(PersonalData->birthDay * 131);
    session_.beginHost(seed, name_, now_);
    if(guestRoom && downloadNonce_)session_.requireDownloadGuest(downloadNonce_);
    if(guestRoom && downloadNonce_)downloadRoomAvailable_=true;
    expectedDownloadGuests_=guestRoom&&!reopen?completed:0;
    page_ = Page::Game; selected_ = 0;
}
void App::startScan(bool guestRoom) {
    if(guest_ && !guestProfileReady_){editName();return;}
    guestRoom_ = guest_ || guestRoom; clientStarted_ = guestJoined_ = false;notice_[0]=0;
    if (!radio_.scan(guestRoom_, now_)) {
        std::snprintf(notice_,sizeof(notice_),"%s",radio_.error);
        if(guestBoot_.valid){radio_.stop();page_=Page::Search;guestRetrying_=true;guestRetryAt_=now_+2000;}
        return;
    }
    page_ = Page::Search; selected_ = 0;
}
bool App::waitingForDownloadedGuests()const{
    return session_.host && session_.count<MAX_PLAYERS && expectedDownloadGuests_>downloadedGuests();
}
unsigned App::downloadedGuests()const{unsigned count=0;for(const auto& player:session_.players)if(player.active && player.limited)++count;return count;}
bool App::frame(uint32_t now, uint32_t down, uint32_t held, uint32_t up, int touchX, int touchY,bool drawFrame) {
    now_ = now;
    if(down || up || (held&KEY_TOUCH))renderPending_=true;
    if (held & KEY_TOUCH) { touchX_ = touchX; touchY_ = touchY; }
    if (down & KEY_TOUCH) { startX_ = touchX_; startY_ = touchY_; }
    click_ = (up & KEY_TOUCH) != 0;
    radio_.tick(now);
    if(guestBoot_.valid && guestJoined_ && !leaving_ && page_==Page::Game && session_.state==State::Error){
        char reason[81];std::snprintf(reason,sizeof(reason),"%s",session_.error);home();std::snprintf(notice_,sizeof(notice_),"%s",reason);
        down=up=0;click_=false;
    }
    if(guestBoot_.valid && !guestJoined_ &&
       (((page_==Page::Search || page_==Page::Linking) && radio_.mode==Radio::Mode::Error) ||
        (page_==Page::Game && session_.state==State::Error))){
        radio_.stop();session_.state=State::Offline;page_=Page::Search;
        clientStarted_=false;guestRetrying_=true;guestRetryAt_=now+2000;
    }
    if(page_==Page::Search && guestRetrying_ && clockDifference(now,guestRetryAt_)>=0 && radio_.idleReady()){
        guestRetrying_=false;
        if(!radio_.scan(true,now)){radio_.stop();guestRetrying_=true;guestRetryAt_=now+2000;}
    }
    if(page_==Page::Search && guestBoot_.valid && radio_.mode==Radio::Mode::Scanning && radio_.roomCount) {
        if(radio_.connect(0,now))page_=Page::Linking;
    }
#ifndef GARTIC_GUEST
    if(page_==Page::WiiReceive && radio_.wii.haveReceivedData && !radio_.wii.captureHandled &&
       (radio_.wii.stage==WiiMiiReceiver::Stage::Complete || radio_.wii.stage==WiiMiiReceiver::Stage::Error || radio_.mode==Radio::Mode::Error)){
        auto& w=radio_.wii;w.captureHandled=true;
        miiStorage_.captureWii(w.receivedData,sizeof(w.receivedData),w.importReport,radio_.mode==Radio::Mode::Error?radio_.error:w.label());
    }
    if(page_==Page::WiiReceive && radio_.wii.stage==WiiMiiReceiver::Stage::Complete){
        avatarDraft_=radio_.wii.avatar;radio_.stop();
        miiEditor_.begin(avatarDraft_);miiExitDialog_=false;profileDirty_=true;profilePreviewReady_=false;selected_=0;
        page_=Page::WiiReceived;
        // A touch/A press begun on the transfer screen must not also dismiss
        // the received-Mii confirmation. Wireless completion stays automatic.
        down=up=0;click_=false;startX_=startY_=-1;
    }
    if(page_==Page::DownloadTransfer && !finishingDownload_ && radio_.downloader.delivered()) {
        finishingDownload_=radio_.finishDownload();
    }
    if(page_==Page::DownloadTransfer && finishingDownload_ && radio_.downloadStopped()) {
        finishingDownload_=false;startHost(true);
    }
#endif
    if (page_ == Page::Linking && radio_.mode == Radio::Mode::Connected && !clientStarted_) {
        session_.setPhoto(photo_);session_.beginClient(name_, now);
        if(guestBoot_.valid)session_.setDownloadGuest(guestBoot_.nonce);
        clientStarted_ = true; page_ = Page::Game;
    }
    if (page_ == Page::Game || page_ == Page::Settings) {
        session_.setLocalSignal(radio_.signalLevel());
        radio_.poll(session_, now);
        session_.tick(now, radio_.mask());
        if (session_.host) radio_.allowJoining(session_.state == State::Lobby);
        if (radio_.mode == Radio::Mode::Error && session_.state != State::Error) session_.abort(radio_.error);
        if (page_ == Page::Settings && session_.state != State::Lobby) {page_ = Page::Game;selected_ = 0;}
        if (session_.state == State::Error) clearDialog_ = pendingSubmit_ = drawingTools_ = drawExitDialog_ = false;
        if(session_.state!=State::Lobby)modeChoicePopup_=false;
        if(guestBoot_.valid && session_.state==State::Lobby)guestJoined_=true;
        if (serial_ != session_.taskSerial) {
            serial_ = session_.taskSerial; canvas_.reset(); input_[0] = 0;shifted_=symbols_=false;keyFocus_=0;
            pendingSubmit_ = clearDialog_ = false; stroke_ = pointValid_ = false; notice_[0] = 0;
            drawingTools_=drawExitDialog_=drawingConfirm_=erasing_=false;
        }
#ifdef GP_RADIO_STRESS
        // Development-only traffic fixture: force raw 20 KiB images through
        // uploads and guest caching instead of highly compressible strokes.
        if(session_.state==State::Playing && session_.taskKind()==EntryKind::Image && !canvas_.undoCount()) {
            canvas_.beginStroke();
            for(int i=0;i<PIXELS;++i)canvas_.pixels[i]=uint8_t(((i*13)^((i/WIDTH)*7)^(session_.slot*3))&15);
        }
#endif
        if (session_.state == State::Playing && session_.roundExpired()) {
            pendingSubmit_ = true; clearDialog_ = stroke_ = pointValid_ = false;
            drawingTools_=drawExitDialog_=drawingConfirm_=false;
        }
        if (pendingSubmit_ && session_.state == State::Playing) submit();
    }
    if(leaving_ && page_==Page::Game &&
       ((session_.host?session_.idleAll():!session_.transport.busy(0)) || clockDifference(now_,leaveAt_)>=0))home();
    updateChat();
#ifndef GARTIC_GUEST
    updateResultSave();
#endif
    handle(down,held,up);
    if(!drawFrame)return false;
#ifndef GARTIC_GUEST
    if(page_==Page::DownloadTransfer){if(downloadViewChanged())renderPending_=true;}
    else downloadViewValid_=false;
#endif
    const RenderView view=renderView();
    bool retain=false;
#ifndef GARTIC_GUEST
    // Native preview preparation and Wii transfer artwork have their own
    // renderer lifecycles. Keep servicing those conservatively.
    retain=editingMii() || page_==Page::WiiScan || page_==Page::WiiReceive;
#endif
#ifdef GP_NATIVE_TRACE
    retain=true;
#endif
    if(!retain && !renderPending_ && renderedViewValid_ && view==renderedView_)return false;
    render();
    renderGuestSignal();
    session_.confirmRevealDisplayed();
    renderedView_=view;renderedViewValid_=true;renderPending_=false;
#ifdef GP_NATIVE_TRACE
    char diag[80];
    top.rect(0,126,256,50,Background);
    std::snprintf(diag,sizeof(diag),"R%d S%d CB%lu D%lu",int(radio_.mode),int(session_.state),static_cast<unsigned long>(radio_.callbacks),static_cast<unsigned long>(radio_.dataCallbacks)); top.text(0,128,diag);
    std::snprintf(diag,sizeof(diag),"RX%lu BAD%lu TX%d M%04x",static_cast<unsigned long>(radio_.receivedPackets),static_cast<unsigned long>(session_.transport.rejected),radio_.lastSend,unsigned(radio_.mask())); top.text(0,142,diag);
    std::snprintf(diag,sizeof(diag),"MAGIC%08lx",static_cast<unsigned long>(radio_.lastMagic));top.text(0,156,diag);
    top.rect(0,178,256,14,Background);
    std::snprintf(diag,sizeof(diag),"F%lu SEEN%lu",static_cast<unsigned long>(now_),static_cast<unsigned long>(session_.transport.lastSeen(session_.host?1:0)));top.text(0,180,diag);
#endif
    return true;
}
App::RenderView App::renderView()const{
    RenderView view{};unsigned n=0;
    auto add=[&](uint32_t value){view.values[n++]=value;};
    add(unsigned(page_));add(unsigned(radio_.mode));add(unsigned(session_.state));
    add(session_.revision);add(session_.taskSerial);add(selected_);add(keyFocus_);
    add(color_);add(widthIndex_);add(preset_);add(downloadPlayers_);add(expectedDownloadGuests_);
    add(guest_ | (guestRoom_<<1) | (guestProfileReady_<<2) | (downloadRoomAvailable_<<3));
    add(clearDialog_ | (shifted_<<1) | (symbols_<<2) | (pendingSubmit_<<3) | (stroke_<<4) |
        (drawingTools_<<5) | (erasing_<<6) | (drawExitDialog_<<7) | (drawingConfirm_<<8));
    add(chatOpen_ | (chatCompose_<<1) | (modeChoicePopup_<<2));
    add(chatUnread_);add(chatScroll_);add(chatReactionId_);add(chatReactionY_);add(chatReactionFocus_);
    add(modeFocus_);add(modeChoiceFocus_);
    add(chatToast_ && now_-chatToastAt_<3500?chatToast_:0);
    add(session_.chatRevision());
    add(session_.chatSending() | (session_.chatFailed()<<1) | (session_.reactionSending()<<2) | (session_.reactionFailed()<<3));
    add(guestSignalHeader()?radio_.signalLevel():0);
    std::memcpy(view.name,name_,sizeof(view.name));std::memcpy(view.notice,notice_,sizeof(view.notice));
    std::memcpy(view.input,input_,sizeof(view.input));std::memcpy(view.draft,chatDraft_,sizeof(view.draft));
    if(radio_.mode==Radio::Mode::Error)std::memcpy(view.error,radio_.error,sizeof(view.error));
    if(page_==Page::Search){
        add(radio_.roomCount);
        for(int i=0;i<std::min(4,radio_.roomCount);++i){
            const auto& room=radio_.rooms[i];std::memcpy(view.rooms[i],room.name,sizeof(view.rooms[i]));
            add(room.ap.nintendo.game_id);add(room.ap.nintendo.players_current);add(room.ap.nintendo.players_max);
        }
    }
    if(page_==Page::Game || page_==Page::Settings){
        add(session_.host);add(session_.slot);add(session_.count);add(session_.stage);add(session_.chain);
        add(session_.submittedMask);add(session_.settings.textSeconds);add(session_.settings.drawingSeconds);
        add(session_.canStart());add(session_.canNavigate());add(session_.waitingForStart());
        if(session_.state==State::Playing || session_.state==State::Preparing ||
           session_.state==State::Sending || session_.state==State::Waiting){
            add(session_.timeLeftSeconds());add(session_.previewSeconds());add(session_.referenceVisible());
        }
        if(session_.state==State::SelectingMode)add(session_.votingSeconds());
        if(session_.state==State::Reveal || session_.state==State::LoadingReveal){add(session_.displayedFrame());add(session_.animationPlaying());}
        if(session_.state==State::Sending)add(session_.transport.progress(0));
        if(session_.state==State::CachingResults)add(session_.resultsReceived());
        for(int i=0;i<MAX_PLAYERS;++i){
            const auto& player=session_.players[i];add(player.active | (player.ready<<1) | (player.limited<<2));
            if(!player.active)continue;
            add(player.photoId);add(session_.playerSynchronized(i));add(session_.playerSignalLevel(i));
            if(session_.state==State::Lobby){add(session_.photoProgress(i));add(session_.playerPhotosReady(i));}
            else if(session_.state==State::LoadingMode)add(session_.modeProgress(i));
            else if(session_.state==State::CachingResults)add(session_.resultProgress(i));
            else if(session_.state==State::Reveal || session_.state==State::LoadingReveal)add(session_.revealProgress(i));
        }
    }
#ifndef GARTIC_GUEST
    add(resultsMenu_);add(resultsMenuFocus_);
    add(drawingStorage_.busy());add(drawingStorage_.progress());add(drawingStorage_.savedCount());
    add(resultNoticeAt_ && now_-resultNoticeAt_<5000);
    if(page_==Page::SavedDrawings){
        add(galleryPlaying_);add(drawingStorage_.galleryFrame());add(drawingStorage_.galleryPosition());
        add(drawingStorage_.galleryCount());add(drawingStorage_.galleryReady());
    }
#endif
    return view;
}
#ifndef GARTIC_GUEST
bool App::downloadViewChanged(){
    DownloadView view{};
    const auto& sender=radio_.downloader;
    view.target=uint8_t(sender.target());view.connected=uint8_t(sender.connected());
    view.completed=uint8_t(sender.completed());view.progress=uint8_t(sender.progress());
    view.mode=uint8_t(radio_.mode);
    view.flags=uint8_t(finishingDownload_ | (sender.collecting()<<1) |
        (radio_.canFinishDownload()<<2) | ((sender.failed()>0)<<3));
    for(unsigned i=0;i<sender.target();++i){
        const auto& peer=sender.peer(i);
        view.known[i]=peer.known;view.stage[i]=uint8_t(peer.sender.state);
        view.percent[i]=uint8_t(peer.sender.progress());
        view.final[i]=peer.sender.stationBytes()==peer.sender.stationSize();
    }
    if(radio_.mode==Radio::Mode::Error)std::snprintf(view.error,sizeof(view.error),"%s",radio_.error);
    if(downloadViewValid_ && !std::memcmp(&view,&downloadView_,sizeof(view)))return false;
    downloadView_=view;downloadViewValid_=true;return true;
}
#endif
void App::handle(uint32_t down, uint32_t held, uint32_t up) {
    if(modeChoicePopup_){handleModeChoice(down);return;}
#ifndef GARTIC_GUEST
    if(handleResultsMenu(down))return;
#endif
    if(handleChat(down,held,up))return;
    if (clearDialog_ || drawExitDialog_) {
        if(down & (KEY_LEFT|KEY_RIGHT))drawingConfirm_=!drawingConfirm_;
        const auto& cancel=drawingui::Cancel;const auto& confirm=drawingui::Confirm;
        bool activate=(down & KEY_A)!=0;
        if(hit(cancel.x,cancel.y,cancel.w,cancel.h)){drawingConfirm_=false;activate=true;}
        if(hit(confirm.x,confirm.y,confirm.w,confirm.h)){drawingConfirm_=true;activate=true;}
        if(down & KEY_B){drawingConfirm_=false;activate=true;}
        if(activate){
            if(drawingConfirm_){
                if(clearDialog_)canvas_.clear();
                else if(page_==Page::PracticeDraw)home();
                else session_.abort("A player ended the session.");
            }
            clearDialog_=drawExitDialog_=drawingConfirm_=stroke_=pointValid_=false;
        }
        return;
    }
    switch (page_) {
#ifndef GARTIC_GUEST
    case Page::Home:
        if(guest_){selectPreset();break;}
        if((down&KEY_X)||hit(8,177,83,15)){openDrawingGallery();break;}
        if(down & KEY_UP)selected_=(selected_+2)%3;
        if(down & KEY_DOWN)selected_=(selected_+1)%3;
        for(int i=0;i<3;++i)if(hit(18,21+i*53,220,40)){selected_=i;down|=KEY_A;}
        if(down & KEY_Y){page_=Page::PracticeText;std::strcpy(input_,"A cat flying a kite");shifted_=symbols_=false;keyFocus_=0;break;}
        if(down & KEY_A){
            if(selected_==0){page_=Page::Modes;selected_=0;}
            else if(selected_==1)editName();
            else {page_=Page::AvatarMenu;selected_=0;}
        }
        break;
    case Page::SavedDrawings:handleDrawingGallery(down);break;
    case Page::Modes:
        if(guest_){selectPreset();break;}
        if(down & (KEY_UP|KEY_DOWN))selected_=1-selected_;
        if(hit(12,37,232,54)){selected_=0;down|=KEY_A;}
        if(hit(12,105,232,54)){selected_=1;down|=KEY_A;}
        if(down & KEY_A){page_=selected_?Page::DownloadSetup:Page::Local;selected_=0;}
        if((down & KEY_X)||hit(191,163,53,22))page_=Page::Help;
        if((down & KEY_B)||hit(12,163,57,22))home();
        break;
    case Page::Help:
        if((down & (KEY_A|KEY_B))||hit(16,156,224,28)){page_=Page::Modes;selected_=0;}
        break;
    case Page::Local:
        if(guest_){selectPreset();break;}
        if(down & (KEY_UP|KEY_DOWN))selected_=1-selected_;
        if(hit(16,46,224,38)){selected_=0;down|=KEY_A;}
        if(hit(16,100,224,38)){selected_=1;down|=KEY_A;}
        if(down & KEY_A){if(selected_==0)startHost(false);else startScan(false);}
        if((down & KEY_B)||hit(16,154,224,24)){page_=Page::Modes;selected_=0;}
        break;
    case Page::DownloadSetup:
        if(guest_){selectPreset();break;}
        if((down & KEY_LEFT) || hit(12,54,42,28))downloadPlayers_=std::max(2u,downloadPlayers_-1);
        if((down & KEY_RIGHT) || hit(202,54,42,28))downloadPlayers_=std::min(unsigned(MAX_PLAYERS),downloadPlayers_+1);
        if(downloadRoomAvailable_ && ((down&KEY_START)||hit(16,128,224,26))){startHost(true,true);break;}
        if (hit(16,downloadRoomAvailable_?96:100,224,downloadRoomAvailable_?28:34) || (down & KEY_A)) {
            if(!downloadNonce_){downloadNonce_=uint32_t(std::rand())^(now_*2654435761u);if(!downloadNonce_)downloadNonce_=1;}
            if(radio_.startDownload(name_,now_,downloadNonce_,downloadPlayers_-1)){page_=Page::DownloadTransfer;finishingDownload_=false;notice_[0]=0;}
            else {std::snprintf(notice_,sizeof(notice_),"%s",radio_.error);}
        }
        if ((down & KEY_B) || hit(16,downloadRoomAvailable_?162:146,224,downloadRoomAvailable_?22:30)) home();
        break;
    case Page::DownloadTransfer:
        if(guest_){selectPreset();break;}
        if ((down & KEY_B) || hit(16,152,224,30)) {finishingDownload_=false;home();}
        else if(!finishingDownload_){
            bool failed=radio_.downloader.state==DownloadSender::State::Error;
            if(failed && ((down & KEY_A)||hit(16,126,108,20)))radio_.retryDownload(now_);
            else if(radio_.downloader.collecting() && !failed && ((down & KEY_A)||hit(16,126,224,20)))radio_.downloader.startWithConnected();
            else if((down & KEY_START)||hit(failed?134:16,126,failed?110:224,20))finishingDownload_=radio_.finishDownload();
        }
        break;
#else
    case Page::Home:case Page::Modes:case Page::Help:case Page::Local:case Page::DownloadSetup:case Page::DownloadTransfer:case Page::SavedDrawings:
        selectPreset();break;
#endif
    case Page::GuestReconnect:
        if((down&(KEY_A|KEY_START))||hit(16,54,224,36))startScan(true);
        else if((down&KEY_B)||hit(16,108,224,32))selectPreset();
        break;
    case Page::Search:
        if (down & KEY_UP) selected_=std::max(0,selected_-1);
        if (down & KEY_DOWN) selected_=std::min(std::max(0,radio_.roomCount-1),selected_+1);
        for (int i=0;i<std::min(4,radio_.roomCount);++i) if (hit(12,32+i*30,232,26)) { selected_=i; down|=KEY_A; }
        if ((down & KEY_A) && radio_.connect(selected_,now_)) {guestRoom_=guest_||radio_.rooms[selected_].ap.nintendo.game_id==GUEST_GAME_ID;page_=Page::Linking;}
        if ((down & KEY_B) || hit(16,160,224,25)) home();
        break;
    case Page::Linking:
        if ((down & KEY_B) || hit(16,145,224,34)) home();
        break;
    case Page::WiiScan:case Page::WiiReceive:case Page::WiiReceived:
    case Page::AvatarMenu:case Page::AvatarGender:case Page::AvatarEditor:case Page::Presets:
        handleProfile(down,held);break;
    case Page::Name:
        handleKeyboard(down,true);
        break;
#ifndef GARTIC_GUEST
    case Page::PracticeText:
        handleKeyboard(down);
        break;
    case Page::PracticeDraw:
        drawingInput(down,held,up);
        break;
    case Page::PracticeResult:
        if (hit(16,96,224,32) || (down & KEY_A)) { page_=Page::PracticeText; std::strcpy(input_,practicePrompt_);shifted_=symbols_=false;keyFocus_=0; }
        if (hit(16,146,224,32) || (down & KEY_B)) home();
        break;
#else
    case Page::PracticeText:case Page::PracticeDraw:case Page::PracticeResult:selectPreset();break;
#endif
    case Page::Settings: {
        if (down & (KEY_UP|KEY_DOWN)) selected_ = 1-selected_;
        if (session_.host) {
            for (int row=0; row<2; ++row) {
                int direction = 0, y = 44+row*58;
                if (hit(12,y,42,30)) direction = -1;
                if (hit(202,y,42,30)) direction = 1;
                if (selected_==row && (down & KEY_LEFT)) direction = -1;
                if (selected_==row && (down & (KEY_RIGHT|KEY_A))) direction = 1;
                if (direction) {
                    selected_ = row;
                    uint16_t value = row ? session_.settings.drawingSeconds : session_.settings.textSeconds;
                    int preset = 0; while (preset<TIMER_PRESET_COUNT-1 && TIMER_PRESETS[preset]!=value) ++preset;
                    value = TIMER_PRESETS[(preset+direction+TIMER_PRESET_COUNT)%TIMER_PRESET_COUNT];
                    session_.setSettings(row?session_.settings.textSeconds:value,row?value:session_.settings.drawingSeconds);
                }
            }
        }
        if ((down & (KEY_B|KEY_START)) || hit(16,152,224,30)) {page_=Page::Game;selected_=0;}
        break;
    }
    case Page::Game:
        if (session_.state == State::Error) { if (!leaving_ && ((down & (KEY_A|KEY_B)) || hit(16,140,224,34))) home(); break; }
        if (session_.state == State::Lobby) {
            if (down & (KEY_LEFT|KEY_RIGHT)) selected_=1-selected_;
            if ((down & KEY_X) || (!guest_ && hit(12,162,110,22)) || ((down & KEY_A) && selected_==1)) {page_=Page::Settings;selected_=0;break;}
            if(session_.host && (down & KEY_Y) && waitingForDownloadedGuests() && session_.count>=2)expectedDownloadGuests_=downloadedGuests();
            if (session_.host) { if (session_.canStart() && !waitingForDownloadedGuests() && ((down & KEY_START) || ((down & KEY_A) && selected_==0) || hit(134,162,110,22))) {modeChoicePopup_=true;modeChoiceFocus_=0;} }
            else if (((down & KEY_A) && selected_==0) || hit(guest_?52:134,162,guest_?152:110,22)) session_.setReady(!session_.players[session_.slot].ready);
            if (down & KEY_B) { session_.abort("A player left the room."); leaving_=true;leaveAt_=now_+750; }
        } else if(session_.state==State::SelectingMode){handleModeSelection(down);break;}
        else if(session_.state==State::LoadingMode){
            if(session_.host && ((down&KEY_B)||hit(30,162,196,22)))session_.cancelModeSelection();
            else if(!session_.host && (down&KEY_B)){session_.abort("A player left the room.");leaving_=true;leaveAt_=now_+750;}
            break;
        } else if (session_.state == State::Playing && !pendingSubmit_) {
            if (session_.taskKind()==EntryKind::Image) {if(!session_.previewingReference())drawingInput(down,held,up);down&=~KEY_SELECT;}
            else handleKeyboard(down);
        } else if (session_.state == State::Reveal && session_.host) {
            const auto layout=revealLayout(session_.animatedResults());
            auto tapped=[&](const drawingui::Rect& r){return hit(r.x,r.y,r.w,r.h);};
            if(session_.animatedResults() && ((down&KEY_X)||tapped(layout.play)))session_.togglePlayback();
            if ((down & KEY_LEFT) || tapped(layout.previous)) session_.navigate(-1);
            if ((down & KEY_RIGHT) || tapped(layout.next)) session_.navigate(1);
            if ((down & KEY_START) || tapped(layout.back)) session_.returnLobby();
        }
        if (down & KEY_SELECT) { session_.abort("The host ended the session."); }
        break;
    }
}
void App::handleKeyboard(uint32_t down, bool nameEdit) {
    char* edit=chatCompose_?chatDraft_:input_;
    if(nameEdit && !guest_ && (down & KEY_SELECT)){home();return;}
    if(down & KEY_X){symbols_=!symbols_;keyFocus_=0;}
    Key keys[KEYBOARD_MAX_KEYS]; int n=keyboardKeys(keys,symbols_), chosen=-1;
    keyFocus_=std::clamp(keyFocus_,0,n-1);
    if (down & KEY_LEFT) keyFocus_=keyboardFocus(keys,n,keyFocus_,-1,0);
    if (down & KEY_RIGHT) keyFocus_=keyboardFocus(keys,n,keyFocus_,1,0);
    if (down & KEY_UP) keyFocus_=keyboardFocus(keys,n,keyFocus_,0,-1);
    if (down & KEY_DOWN) keyFocus_=keyboardFocus(keys,n,keyFocus_,0,1);
    if (down & (KEY_L|KEY_R)) shifted_=!shifted_;
    if (down & KEY_B) { size_t len=std::strlen(edit); if(len) edit[len-1]=0; }
    if (down & KEY_START) { finishText(nameEdit); return; }
    if (down & KEY_A) chosen=keyFocus_;
    for (int i=0;i<n;++i) if(hit(keys[i].x,keys[i].y,keys[i].w,keys[i].h)) {chosen=i;keyFocus_=i;}
    if (chosen<0) return;
    Key& key=keys[chosen];
    if(key.action==KeyAction::Erase) {size_t len=std::strlen(edit);if(len)edit[len-1]=0;}
    else if(key.action==KeyAction::Shift) shifted_=!shifted_;
    else if(key.action==KeyAction::Finish) finishText(nameEdit);
    else if(key.action==KeyAction::Symbols) {symbols_=!symbols_;keyFocus_=keyboardKeys(keys,symbols_)-3;}
    else {
        size_t length=std::strlen(edit); size_t limit=chatCompose_?CHAT_LIMIT:nameEdit?NAME_LIMIT:TEXT_LIMIT;
        if(length<limit) {char c=key.value;if(shifted_&&c>='a'&&c<='z')c=char(c-'a'+'A');edit[length]=c;edit[length+1]=0;}
    }
}
void App::finishText(bool nameEdit) {
    if(chatCompose_){
        if(session_.sendChat(chatDraft_)){chatDraft_[0]=0;chatCompose_=false;chatScroll_=0;}
        return;
    }
    if(nameEdit) {
        bool hasName=false;for(const char* c=input_;*c;++c)if(*c!=' ')hasName=true;
        if(!hasName){std::strcpy(notice_,"Enter a name first.");return;}
        std::snprintf(name_,sizeof(name_),"%.*s",NAME_LIMIT,input_);
        if(guest_)selectPreset();else {page_=Page::Home;selected_=0;}return;
    }
    bool nonspace=false;for(const char* p=input_;*p;++p)if(*p!=' ')nonspace=true;
    if(!nonspace) {std::strcpy(notice_,"Write a sentence first.");return;}
    if(page_==Page::PracticeText) {std::strcpy(practicePrompt_,input_);canvas_.reset();page_=Page::PracticeDraw;notice_[0]=0;
        drawingTools_=drawExitDialog_=clearDialog_=drawingConfirm_=erasing_=stroke_=pointValid_=false;return;}
    pendingSubmit_=true;submit();
}
void App::submit() {
    bool ok;
    if(session_.taskKind()==EntryKind::Text) ok=session_.submitText(input_);
    else {
        packImage(canvas_.pixels,packed_);
        if((session_.currentRule().flags&LockedUnderlay) && session_.previous.kind==EntryKind::Image)
            for(int i=0;i<IMAGE_BYTES;++i){uint8_t base=session_.previous.image[i];if(!(packed_[i]&15))packed_[i]|=base&15;if(!(packed_[i]&240))packed_[i]|=base&240;}
        ok=session_.submitImage(packed_);
    }
    if(ok) {pendingSubmit_=false;notice_[0]=0;}
}
void App::drawingInput(uint32_t down, uint32_t held, uint32_t up) {
    auto tapped=[&](const drawingui::Rect& r){return hit(r.x,r.y,r.w,r.h);};
    auto endStroke=[&](){stroke_=pointValid_=false;};
    if(down & (KEY_B|KEY_SELECT)){
        if(drawingTools_)drawingTools_=false;
        else {drawExitDialog_=true;drawingConfirm_=false;}
        endStroke();return;
    }
    if((down & KEY_X)||tapped(drawingui::Tools)|| (drawingTools_&&tapped(drawingui::Close))){
        drawingTools_=!drawingTools_;endStroke();return;
    }
    if((down & KEY_L)||tapped(drawingui::Undo)){canvas_.undo();drawingTools_=false;endStroke();return;}
    if(down & KEY_R)widthIndex_=(widthIndex_+1)%3;
    if((down & KEY_Y)||tapped(drawingui::Eraser)){erasing_=!erasing_;drawingTools_=false;endStroke();return;}
    if(tapped(drawingui::Clear)){clearDialog_=true;drawingConfirm_=drawingTools_=false;endStroke();return;}
    if((down & KEY_START)||tapped(drawingui::Done)) {
        drawingTools_=false;endStroke();
        if(page_==Page::PracticeDraw) {packImage(canvas_.pixels,packed_);page_=Page::PracticeResult;}
        else {pendingSubmit_=true;submit();}
        return;
    }
    if(drawingTools_){
        int move=0;if(down & KEY_LEFT)--move;if(down & KEY_RIGHT)++move;
        if(down & KEY_UP)move-=8;
        if(down & KEY_DOWN)move+=8;
        if(move){color_=(color_+move+16)%16;erasing_=false;}
        for(int i=0;i<16;++i)if(tapped(drawingui::swatch(i))){color_=i;erasing_=drawingTools_=false;}
        for(int i=0;i<3;++i)if(tapped(drawingui::brush(i))){widthIndex_=i;drawingTools_=false;}
        if(down & KEY_A)drawingTools_=false;
        endStroke();return;
    }
    const bool onCanvas=inside(touchX_,touchY_,0,0,WIDTH,HEIGHT);
    if((down & KEY_TOUCH)&&onCanvas) {stroke_=pointValid_=true;oldX_=touchX_;oldY_=touchY_;canvas_.beginStroke();}
    if((held & KEY_TOUCH)&&stroke_) {
        if(onCanvas) {
            const uint8_t ink=erasing_?0:uint8_t(color_);
            if(pointValid_)canvas_.line(oldX_,oldY_,touchX_,touchY_,ink,drawingui::Widths[widthIndex_]);
            else canvas_.line(touchX_,touchY_,touchX_,touchY_,ink,drawingui::Widths[widthIndex_]);
            oldX_=touchX_;oldY_=touchY_;pointValid_=true;
        } else pointValid_=false;
    }
    if(up & KEY_TOUCH) {stroke_=false;pointValid_=false;}
}
void App::drawKeyboard(bool nameEdit) {
    bottom.clear(ConnectionBase);bottom.panel(4,4,248,184);bottom.panel(8,8,240,40);
    if(nameEdit){bottom.label(16,20,input_,TextStyle::Body);bottom.rect(17+Screen::measure(input_,TextStyle::Body),18,1,16,Accent);}
    else if(page_==Page::Game && (session_.currentRule().flags&HiddenWork)){
        char hidden[56];std::snprintf(hidden,sizeof(hidden),"Hidden sentence (%u characters)",unsigned(std::strlen(input_)));bottom.textBox(16,12,hidden,guestSignalHeader()?208:224,36);
    }else bottom.textBox(16,12,input_,guestSignalHeader()?208:224,36);
    Key keys[KEYBOARD_MAX_KEYS];int n=keyboardKeys(keys,symbols_);
    for(int i=0;i<n;++i) {
        char label[8]{};
        if(keys[i].action==KeyAction::Erase)std::strcpy(label,"DEL");
        else if(keys[i].action==KeyAction::Shift)std::strcpy(label,shifted_?"ABC":"abc");
        else if(keys[i].action==KeyAction::Finish)std::strcpy(label,chatCompose_?"SEND":"DONE");
        else if(keys[i].action==KeyAction::Symbols)std::strcpy(label,symbols_?"ABC":"#+=");
        else if(keys[i].value==' ')std::strcpy(label,"SPACE");
        else {label[0]=keys[i].value;if(shifted_&&label[0]>='a'&&label[0]<='z')label[0]=char(label[0]-'a'+'A');}
        bottom.button(keys[i].x,keys[i].y,keys[i].w,keys[i].h,label,keyFocus_==i);
    }
}
void App::drawCanvasTools() {
    bottom.clear(White);
    const bool playing=page_==Page::Game;
    const auto rule=playing?session_.currentRule():RoundRule{};
    if(!(rule.flags&HiddenWork)){
        if((rule.flags&Underlay) && session_.previous.kind==EntryKind::Image){
            for(int i=0;i<PIXELS;++i){uint8_t color=canvas_.pixels[i];bottom.pixels[i]=uint8_t(color+1);
                if(!color){uint8_t base=uint8_t((session_.previous.image[i/2]>>((i%2)*4))&15);if(base)bottom.pixels[i]=(rule.flags&LockedUnderlay)?uint8_t(base+1):uint8_t(Edge);}}
        }else bottom.editing(canvas_.pixels);
    }else {bottom.rounded(54,67,148,25,5,Panel,Edge);bottom.centerLabel(75,"Your drawing is hidden",TextStyle::Small,Muted);}
    drawingui::toolbar(bottom,color_,widthIndex_,erasing_,drawingTools_,canvas_.undoCount()>0);
    if(drawingTools_)drawingui::tools(bottom,color_,widthIndex_,erasing_);
    if(clearDialog_||drawExitDialog_)drawingui::dialog(bottom,drawExitDialog_,page_==Page::PracticeDraw,drawingConfirm_);
}
void App::drawDrawingHeader(bool practice){
    if(!practice && session_.previous.kind!=EntryKind::Text){
        top.backdrop();char label[70];std::snprintf(label,sizeof(label),"%s %u/%u",modeName(session_.gameMode()),unsigned(session_.stage+1),session_.rounds());
        top.label(9,8,label,TextStyle::Small);
        if(session_.previewingReference())std::snprintf(label,sizeof(label),"Remember: %d",session_.previewSeconds());
        else if(session_.timedRound())std::snprintf(label,sizeof(label),"%d:%02d",session_.timeLeftSeconds()/60,session_.timeLeftSeconds()%60);
        else std::snprintf(label,sizeof(label),"Untimed");
        top.label(247-Screen::measure(label,TextStyle::Small),8,label,TextStyle::Small,Muted);
        if(session_.previous.kind==EntryKind::Image && session_.referenceVisible())top.picture(session_.previous.image);
        else {top.panel(8,35,240,105);top.wrapped(20,58,session_.taskInstruction(),216,Ink,13);
            std::snprintf(label,sizeof(label),"%d / %u submitted",session_.submittedCount(),unsigned(session_.count));top.centerLabel(155,label,TextStyle::Small,Muted);
            top.rect(8,174,240,12,Panel);top.centerLabel(174,"L: undo   R: size   X: tools",TextStyle::Small,Muted);}
        return;
    }
    drawingui::heading(top,practice?practicePrompt_:session_.previous.text,practice,int(session_.stage+1),int(session_.count),
        !practice&&session_.timedRound(),practice?0:session_.timeLeftSeconds(),int(session_.settings.drawingSeconds),
        practice?0:session_.submittedCount(),color_,widthIndex_,erasing_,practice?0:int(session_.rounds()),practice?0:int(session_.roundDurationMs()/1000));
}
void App::renderLobby() {
    top.backdrop(true,true);top.centerLabel(13,"Game room",TextStyle::Heading);char buffer[80];
    if(waitingForDownloadedGuests())std::snprintf(buffer,sizeof(buffer),"Waiting for %u Download Play guest(s)",expectedDownloadGuests_-downloadedGuests());
    else std::snprintf(buffer,sizeof(buffer),"%s",session_.host?"Ready when everyone has joined":"Waiting for host");
    top.centerLabel(39,buffer,Screen::measure(buffer,TextStyle::Small)<=232?TextStyle::Small:TextStyle::Compact,Muted);
    if(waitingForDownloadedGuests())top.centerLabel(54,"Y: use joined players",TextStyle::Small,Muted);
    else {char writing[16],drawing[16];durationLabel(writing,sizeof(writing),session_.settings.textSeconds);durationLabel(drawing,sizeof(drawing),session_.settings.drawingSeconds);
        std::snprintf(buffer,sizeof(buffer),"Text %s / Draw %s",writing,drawing);top.centerLabel(55,buffer,TextStyle::Small,Muted);}
    int row=0;for(int i=0;i<MAX_PLAYERS;++i)if(session_.players[i].active)top.photo(session_.count==1?128:17+row++*222/std::max(1,int(session_.count)-1),150,70,session_.playerPhoto(i));
    std::snprintf(buffer,sizeof(buffer),"%u / 8 players",unsigned(session_.count));top.panel(84,156,88,20);top.centerLabel(162,buffer,TextStyle::Small);
    top.centerLabel(178,modeChoicePopup_?"A: choose    B: cancel":"X: timers    B: leave room",TextStyle::Small,Muted);
    bottom.backdrop();bottom.text(14,14,"PLAYERS",Accent);
    bottom.text(88,14,"DL / ROM",Muted);

    row=0;
    for(int i=0;i<MAX_PLAYERS;++i)if(session_.players[i].active){
        int y=32+row++*16;bottom.rect(8,y,240,16,i==session_.slot?DarkAccent:(row%2?Panel:Background));
        const MiiPhoto& photo=session_.playerPhoto(i);auto& head=lobbyHeads_[i];
        const uint32_t id=&photo==&presetPhoto(0)?presetPhotoId(0):session_.players[i].photoId;
        if(head.id!=id || !head.region.width){head.id=id;head.region=photoHeadRegion(photo);}
        bottom.photoHead(20,y+8,14,photo,head.region);
        char playerName[NAME_LIMIT+4];std::strcpy(playerName,session_.players[i].name);
        const int nameWidth=session_.host?75:82;
        if(Screen::measure(playerName)>nameWidth){size_t n=std::strlen(playerName);
            while(n && Screen::measure(playerName)+Screen::measure("...")>nameWidth)playerName[--n]=0;
            std::strcat(playerName,"...");}
        bottom.text(35,y+2,playerName);
        if(session_.host && i)bottom.signal(114,y,session_.playerSignalLevel(i));
        int badge=session_.host?134:122,badgeWidth=session_.host?30:35;
        bottom.rounded(badge,y+1,badgeWidth,13,3,DarkAccent,Edge);const char* copy=session_.players[i].limited?"DL":"ROM";
        bottom.label(badge+(badgeWidth-Screen::measure(copy,TextStyle::Small))/2,y+2,copy,TextStyle::Small,Ink);
        char photos[16];std::snprintf(photos,sizeof(photos),"Photo %d%%",session_.photoProgress(i));
        const char* status=!session_.playerPhotosReady(i)?photos:i==0?"Host":!session_.playerSynchronized(i)?"Syncing":session_.players[i].ready?"Ready":"Not ready";
        if(i==0)bottom.icon(175,y+8,Icon::Crown,Accent,10);
        else if(session_.players[i].ready && session_.playerSynchronized(i)){bottom.ellipse(170,y+3,10,10,Accent);bottom.icon(175,y+8,Icon::Check,White,8);}
        else {bottom.ellipse(170,y+4,9,9,Muted);bottom.ellipse(171,y+5,7,7,i==session_.slot?DarkAccent:Panel);}
        bottom.label(186,y+2,status,Screen::measure(status,TextStyle::Small)<=58?TextStyle::Small:TextStyle::Compact);
    }
    if(!guest_)bottom.button(12,162,110,22,"Settings",selected_==1);
    if(session_.host)bottom.button(134,162,110,22,"Start",selected_==0,session_.canStart()&&!waitingForDownloadedGuests());
    else bottom.button(guest_?52:134,162,guest_?152:110,22,session_.players[session_.slot].ready?"Not ready":"Ready",selected_==0);
}
#ifndef GARTIC_GUEST
void App::renderConnectionHelp(){
    auto step=[](Screen& screen,int number,int y,const char* first,const char* second){
        screen.ellipse(17,y+1,17,17,ConnectionLight);
        char digit[2]{char('0'+number),0};screen.label(22,y+3,digit,TextStyle::Button);
        screen.label(42,y,first,TextStyle::Body);
        if(second)screen.label(42,y+14,second,TextStyle::Body);
    };
    top.backdrop();top.centerLabel(17,"How to connect",TextStyle::Heading);
    top.line(20,40,236,40,ConnectionLight);top.icon(30,57,Icon::People,Accent,22);
    top.label(48,48,"Local Play",TextStyle::Button);
    top.label(48,64,"Everyone has the game",TextStyle::Body,Muted);
    step(top,1,87,"Open Gartic Phone DS", "on each console.");
    step(top,2,118,"Choose Local play.","One player selects Host a game.");
    step(top,3,149,"Others select Join a game,", "pick the host, then choose Ready.");
    bottom.backdrop();bottom.icon(29,24,Icon::Wireless,Accent,22);
    bottom.label(48,17,"Download Play",TextStyle::Heading);
    bottom.centerLabel(41,"Only the host needs the game.",TextStyle::Body,Muted);
    bottom.line(20,57,236,57,ConnectionLight);
    step(bottom,1,66,"Host: choose Download Play,", "then start the download.");
    step(bottom,2,97,"Guests: open DS Download Play.", "On a 3DS, select Nintendo DS.");
    step(bottom,3,128,"Choose Gartic Phone DS.", "Pick an avatar, then Ready.");
    bottom.backButton(16,156,224,28);
}
#endif
void App::renderSettings() {
    top.backdrop();bottom.backdrop();top.centerLabel(20,"Room settings",TextStyle::Heading);
    top.wrapped(16,56,session_.host?"Choose the time for writing and drawing. Settings apply to everyone.":"The host chooses the timers. These settings apply to everyone.",224);
    top.wrapped(16,122,"At zero, your current entry is submitted automatically.",224);
    top.centered(174,session_.host?"B: back   Left/Right: preset":"B: back",Muted);
    for (int row=0;row<2;++row) {
        int y=44+row*58;char value[16];durationLabel(value,sizeof(value),row?session_.settings.drawingSeconds:session_.settings.textSeconds);
        bottom.centered(y-20,row?"DRAWING TIME":"WRITING TIME",selected_==row?Ink:Muted);
        bottom.button(12,y,42,30,"<",false,session_.host);bottom.button(202,y,42,30,">",false,session_.host);
        bottom.rect(60,y,136,30,Panel);bottom.centered(y+11,value);
    }
    bottom.button(16,152,224,30,"BACK TO ROOM");
}
void App::renderCache() {
    top.backdrop();bottom.backdrop();top.centerLabel(20,"Preparing the reveal",TextStyle::Heading);
    top.wrapped(16,54,"Downloading the full results to every console for faster viewing.",224);
    int progress=session_.resultProgress(session_.slot);
    if(session_.host) {progress=100;for(int i=1;i<session_.count;++i)progress=std::min(progress,session_.resultProgress(i));}
    char label[48];std::snprintf(label,sizeof(label),"%d%%",progress);top.centered(110,label,Ink,2);
    top.rect(16,144,224,12,Panel);top.rect(16,144,224*progress/100,12,Accent);
    top.centered(172,"Please keep the consoles nearby.",Muted);
    bottom.centered(14,session_.host?"GUEST DOWNLOADS":"DOWNLOADING RESULTS");
    if(session_.host) {
        for(int i=1;i<session_.count;++i) {
            int y=36+(i-1)*20;bottom.text(12,y,session_.players[i].name);
            std::snprintf(label,sizeof(label),"%3d%%",session_.resultProgress(i));bottom.text(202,y,label);
            bottom.rect(12,y+14,232,3,Panel);bottom.rect(12,y+14,232*session_.resultProgress(i)/100,3,Accent);
        }
    } else {
        std::snprintf(label,sizeof(label),"%d / %u entries",session_.resultsReceived(),unsigned(session_.count*session_.rounds()));bottom.centered(58,label);
        bottom.wrapped(16,96,"The reveal starts when everyone has all the results.",224);
    }
    bottom.rect(8,174,240,12,Panel);bottom.centered(174,"Waiting for all consoles...",Muted);
}
void App::renderGame() {
    if(session_.state==State::Lobby) {renderLobby();if(modeChoicePopup_)renderModeChoice();return;}
    if(session_.state==State::SelectingMode){renderModeSelection();return;}
    if(session_.state==State::LoadingMode){renderModeLoading();return;}
    if(session_.state==State::CachingResults) {renderCache();return;}
    top.backdrop();bottom.backdrop();char label[64];
    if(session_.state==State::Error) {
        top.centered(24,"SESSION ENDED");top.wrapped(16,62,session_.error,224);bottom.button(16,140,224,34,"BACK");
        return;
    }
    if(session_.state==State::Joining) {top.centered(40,"JOINING ROOM");bottom.centered(80,"Waiting for the host...");return;}
    if(session_.state==State::Reveal||session_.state==State::LoadingReveal) {
#ifndef GARTIC_GUEST
        resultShownChain_=session_.chain;resultShownFrame_=uint8_t(session_.displayedFrame());
        resultShownMatch_=session_.match;resultShownImage_=session_.previous.kind==EntryKind::Image;
#endif
        std::snprintf(label,sizeof(label),"Chain %u  %s %u/%u",unsigned(session_.chain+1),session_.animatedResults()?"Frame":"Entry",session_.displayedFrame()+1,session_.rounds());
        top.clear(Panel);top.centered(3,label);
        std::snprintf(label,sizeof(label),"By %s",session_.players[session_.previous.author].name);top.centered(18,label,Muted);
        if(session_.previous.kind==EntryKind::Image)top.picture(session_.previous.image);
        else top.wrapped(16,64,session_.previous.text,224);
        const char* name=modeName(session_.gameMode());bottom.label((session_.host?128:114)-Screen::measure(name,TextStyle::Button)/2,15,name,TextStyle::Button);
        if(session_.host) {
            bool enabled=session_.canNavigate();
            const auto layout=revealLayout(session_.animatedResults());
            auto button=[&](const drawingui::Rect& r,const char* text,bool selected,bool active){bottom.button(r.x,r.y,r.w,r.h,text,selected,active);};
            for(int i=1;i<session_.count;++i) {
                int percent=session_.revealProgress(i);
                if(percent==100)std::snprintf(label,sizeof(label),"%-10s DISPLAYED",session_.players[i].name);
                else std::snprintf(label,sizeof(label),"%-10s SEND %3d%%",session_.players[i].name,percent);
                bottom.text(16,layout.firstRow+(i-1)*layout.rowStep,label,Muted);
            }
            button(layout.previous,"PREVIOUS",false,enabled&&session_.chain+session_.stage>0);
            button(layout.next,"NEXT",true,enabled&&(session_.chain!=session_.count-1||unsigned(session_.stage+1)!=session_.rounds()));
            if(session_.animatedResults())button(layout.play,session_.animationPlaying()?"X: Pause":"X: Play",false,enabled);
            button(layout.back,"Back to room",false,enabled);
        } else bottom.wrapped(16,76,"The host moves through each chain. Watch how the sentence changed.",224);
        return;
    }
    if(session_.state==State::Playing && !pendingSubmit_ && session_.taskKind()==EntryKind::Image){
        drawDrawingHeader(false);
        if(session_.previewingReference()){
            bottom.backdrop();bottom.panel(18,48,220,93);bottom.centerLabel(65,"Remember this drawing",TextStyle::Button);
            std::snprintf(label,sizeof(label),"%d",session_.previewSeconds());bottom.centerLabel(92,label,TextStyle::Title);
            bottom.centerLabel(122,"It will disappear before you draw.",TextStyle::Small,Muted);
        }else drawCanvasTools();return;
    }
    std::snprintf(label,sizeof(label),"%s %u/%u",session_.taskKind()==EntryKind::Image?"DRAW":session_.stage?"WRITE / DESCRIBE":"WRITE",unsigned(session_.stage+1),session_.rounds());
    top.centered(8,label);
    if(session_.state!=State::Preparing) {
        if(session_.timedRound()) {int seconds=session_.timeLeftSeconds();std::snprintf(label,sizeof(label),"Time left: %d:%02d",seconds/60,seconds%60);}
        else std::snprintf(label,sizeof(label),"Untimed");
        top.centered(22,label,session_.roundExpired()?Highlight:Muted);
    }
    if(session_.previous.kind==EntryKind::Image && session_.referenceVisible())top.picture(session_.previous.image);
    else {
        top.centered(42,session_.previous.kind==EntryKind::Text?(session_.taskKind()==EntryKind::Image?"Draw this sentence:":"Continue from this sentence:"):"Your next task:",Muted);
        if(session_.previous.kind==EntryKind::Text)top.wrapped(16,68,session_.previous.text,224);
        else top.wrapped(16,68,session_.taskInstruction(),224);
        std::snprintf(label,sizeof(label),"%d/%u submitted",session_.submittedCount(),unsigned(session_.count));top.centered(154,label,Muted);
    }
    if(session_.state==State::Playing&&!pendingSubmit_) {
        if(session_.taskKind()==EntryKind::Image)drawCanvasTools();else drawKeyboard();
        if(notice_[0]&&session_.previous.kind!=EntryKind::Image)top.wrapped(16,116,notice_,224,Highlight);
    } else {
        bottom.centered(42,session_.state==State::Preparing?(session_.waitingForStart()?"STARTING TOGETHER":"GETTING YOUR TASK"):session_.state==State::Waiting?"SUBMITTED":"SENDING");
        std::snprintf(label,sizeof(label),"%d/%u submitted",session_.submittedCount(),unsigned(session_.count));bottom.centered(82,label,Muted);
        bottom.wrapped(16,112,"Please wait for the other players.",224);
        if(session_.state==State::Sending&&!session_.host) {std::snprintf(label,sizeof(label),"Transfer: %d%%",session_.transport.progress(0));bottom.centered(161,label,Muted);}
    }
}
void App::render() {
#ifndef GARTIC_GUEST
    // The creator owns these framebuffers. Keep its cached bitmap when idle;
    // painting a general menu background here invalidates that cache.
    if(page_==Page::AvatarEditor || page_==Page::AvatarGender){renderProfile();return;}
#endif
    top.backdrop();bottom.backdrop();
    if(page_==Page::Game){renderGame();
#ifndef GARTIC_GUEST
        if(!resultsMenu_)renderChat();
        renderResultsMenu();
#else
        renderChat();
#endif
        return;}
    if(page_==Page::Settings){renderSettings();return;}
    switch(page_) {
#ifndef GARTIC_GUEST
    case Page::Home:
        top.title();bottom.backdrop();
        bottom.menuButton(18,21,220,40,"Multiplayer",Icon::People,selected_==0);
        bottom.menuButton(18,74,220,40,"Change Name",Icon::Pencil,selected_==1,name_);
        bottom.menuButton(18,127,220,40,"Change avatar",Icon::Mii,selected_==2);
        bottom.text(14,173,"X: drawings   Y: practice",Muted);bottom.text(199,173,"v0.8.24",Muted);
        if(notice_[0]){top.panel(12,141,232,46);top.textBox(20,146,notice_,216,39,Muted);}
        break;
    case Page::SavedDrawings:renderDrawingGallery();break;
    case Page::Modes:
        top.title();bottom.backdrop();bottom.centerLabel(14,"Multiplayer",TextStyle::Heading);
        bottom.button(12,37,232,54,"",selected_==0);bottom.centerLabel(48,"Local play",TextStyle::Button);bottom.centerLabel(68,"Host or join with your game",TextStyle::Small,Muted);
        bottom.button(12,105,232,54,"",selected_==1);bottom.centerLabel(116,"Download Play",TextStyle::Button);bottom.centerLabel(136,"Send the game or reopen your room",TextStyle::Small,Muted);
        bottom.button(12,163,57,22,"Back");bottom.button(191,163,53,22,"Help");break;
    case Page::Help:
        renderConnectionHelp();break;
    case Page::Local:
        top.backdrop(true);top.centerLabel(24,"Local play",TextStyle::Heading);top.panel(10,65,236,88);top.wrapped(20,79,"Host with your installed copy, or join any room. Installed copies can join Download Play rooms without downloading.",216);
        bottom.backdrop();bottom.button(16,46,224,38,"Host a game",selected_==0);bottom.button(16,100,224,38,"Join a game",selected_==1);bottom.button(16,154,224,24,"Back");break;
    case Page::DownloadSetup:
        top.backdrop(true);bottom.backdrop();top.centerLabel(16,"Download Play",TextStyle::Heading);top.wrapped(16,48,"Send the game to guests first. Installed copies can join the room afterward. Up to eight players in total.",224);
        if(notice_[0])top.wrapped(16,124,notice_,224);
        bottom.centerLabel(14,"Download Play guests",TextStyle::Heading);bottom.centerLabel(33,"Consoles without a copy",TextStyle::Small,Muted);
        bottom.button(12,54,42,28,"<",false,downloadPlayers_>2);bottom.button(202,54,42,28,">",false,downloadPlayers_<MAX_PLAYERS);
        {char count[24];std::snprintf(count,sizeof(count),"%u guest(s)",downloadPlayers_-1);bottom.centered(64,count);}
        if(downloadRoomAvailable_){bottom.button(16,96,224,28,"SEND TO NEW GUESTS");bottom.button(16,128,224,26,"REOPEN GAME ROOM");bottom.button(16,162,224,22,"BACK");}
        else{bottom.button(16,100,224,34,"START DOWNLOADS");bottom.button(16,146,224,30,"BACK");}break;
    case Page::DownloadTransfer: {
        top.backdrop();bottom.backdrop();top.centerLabel(14,"Shared download",TextStyle::Heading);char text[64];
        std::snprintf(text,sizeof(text),"%u/%u connected   %u finished",radio_.downloader.connected(),radio_.downloader.target(),radio_.downloader.completed());top.centered(34,text,Muted);
        top.textBox(16,52,finishingDownload_?"Opening the game room...":radio_.mode==Radio::Mode::Error?radio_.error:radio_.downloader.label(),224,26);
        for(unsigned i=0;i<radio_.downloader.target();++i){
            const auto& p=radio_.downloader.peer(i);int y=84+int(i)*14;
            std::snprintf(text,sizeof(text),"%u  %s",i+1,!p.known?"Waiting for console":p.sender.delivered()?"Game received":p.sender.state==DownloadSender::State::Error?"RETRY NEEDED":p.sender.stageLabel());
            top.text(12,y,text,p.sender.state==DownloadSender::State::Error?Highlight:Muted);
            if(p.known){std::snprintf(text,sizeof(text),"%d%%",p.sender.progress());top.text(244-Screen::measure(text),y,text);}
        }
        int progress=radio_.downloader.progress();top.rect(12,184,232,5,Panel);top.rect(12,184,232*progress/100,5,Accent);
        bool failed=radio_.downloader.failed()>0;
        bottom.wrapped(16,12,finishingDownload_?"Keep every guest powered on.":failed?"Restart Download Play on the failed guest, then tap Retry. Other guests keep their progress.":"Choose this download on every guest. Then select Gartic Phone in each downloaded menu.",224);
        std::snprintf(text,sizeof(text),"%u of %u guests have the game",radio_.downloader.completed(),radio_.downloader.target());bottom.centerLabel(83,text,TextStyle::Small,Muted);
        bottom.centerLabel(104,"Guests choose Ready in the game room.",TextStyle::Small,Muted);
        if(failed){bottom.button(16,126,108,20,"RETRY");bottom.button(134,126,110,20,"OPEN ROOM",false,radio_.canFinishDownload());}
        else if(radio_.downloader.collecting())bottom.button(16,126,224,20,"USE CONNECTED GUESTS",false,radio_.downloader.connected()>0);
        else bottom.button(16,126,224,20,"OPEN GAME ROOM",false,radio_.canFinishDownload()&&!finishingDownload_);
        bottom.button(16,152,224,30,"CANCEL");break;
    }
#else
    case Page::Home:case Page::Modes:case Page::Help:case Page::Local:case Page::DownloadSetup:case Page::DownloadTransfer:case Page::SavedDrawings:
        top.title(true,name_);break;
#endif
    case Page::GuestReconnect:
        top.backdrop(true);top.centerLabel(16,"Ready to rejoin",TextStyle::Heading);top.panel(10,42,236,64);
        top.wrapped(23,55,"Your downloaded game is still here. Rejoin when the host opens the room again.",210);top.photo(128,185,70,photo_);
        bottom.centerLabel(16,"Download Play",TextStyle::Heading);bottom.button(16,54,224,36,"REJOIN HOST",true);
        bottom.button(16,108,224,32,"CHANGE MII");bottom.centerLabel(166,"No new download is needed.",TextStyle::Small,Muted);break;
    case Page::Search:
        top.centered(24,guestBoot_.valid?"WAITING FOR HOST":guestRoom_?"FINDING GUEST HOST":"FINDING LOCAL GAMES");
        top.wrapped(16,72,guestBoot_.valid?"Keep this console on. The host may still be sending the game to other players. You will join automatically.":"Keep the consoles nearby. Select the host's name to join.",224);
        bottom.centerLabel(14,"Nearby rooms",TextStyle::Heading);
        if(!radio_.roomCount)bottom.centered(74,guestBoot_.valid?"Waiting for game room...":"Searching for rooms...");
        for(int i=0;i<std::min(4,radio_.roomCount);++i){char label[40];std::snprintf(label,sizeof(label),"%s %u/%u%s",radio_.rooms[i].name,unsigned(radio_.rooms[i].ap.nintendo.players_current),unsigned(radio_.rooms[i].ap.nintendo.players_max),radio_.rooms[i].ap.nintendo.game_id==GUEST_GAME_ID?"  DL":"");bottom.button(12,32+i*30,232,26,label,selected_==i);}
        bottom.button(16,160,224,25,"BACK");break;
    case Page::Linking:
        top.centered(40,"CONNECTING");top.wrapped(16,78,radio_.mode==Radio::Mode::Error?radio_.error:"Connecting to the selected host...",224);
        bottom.button(16,145,224,34,"BACK");break;
    case Page::WiiScan:case Page::WiiReceive:case Page::WiiReceived:
    case Page::AvatarMenu:case Page::AvatarGender:case Page::AvatarEditor:case Page::Presets:
        renderProfile();break;
    case Page::Name:
        if(guest_)top.title(true);else {top.backdrop(true);top.centerLabel(28,"Your name",TextStyle::Heading);}
        top.panel(14,137,228,35);top.centerLabel(143,"Enter your name (up to 10 characters)",TextStyle::Small);top.centerLabel(158,"X: symbols    L/R: case    B: delete",TextStyle::Small,Muted);drawKeyboard(true);break;
#ifndef GARTIC_GUEST
    case Page::PracticeText:
        top.centered(28,"DRAWING PRACTICE");top.wrapped(16,72,"Write a sentence, then draw it. START submits; B deletes. X opens symbols; L/R changes case.",224);
        if(notice_[0])top.wrapped(16,128,notice_,224,Highlight);
        drawKeyboard();break;
    case Page::PracticeDraw:
        drawDrawingHeader(true);drawCanvasTools();break;
    case Page::PracticeResult:
        top.clear(Panel);top.centered(8,"YOUR DRAWING");top.picture(packed_);bottom.textBox(16,16,practicePrompt_,224,65);
        bottom.button(16,96,224,32,"DRAW AGAIN");bottom.button(16,146,224,32,"HOME");break;
#else
    case Page::PracticeText:case Page::PracticeDraw:case Page::PracticeResult:break;
#endif
    case Page::Game:case Page::Settings:break;
    }
    if(notice_[0]&&page_!=Page::Home&&page_!=Page::PracticeText&&page_!=Page::DownloadSetup&&page_!=Page::GuestReconnect){top.panel(12,141,232,46);top.textBox(20,146,notice_,216,39,Highlight);}
}
} // namespace gp

