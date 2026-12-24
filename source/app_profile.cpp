#include "app.hpp"
#include "mii_renderer.hpp"
#include "mii_native.hpp"
#include "wireless_ui.hpp"
#include "mii_selection.hpp"
#include <algorithm>
#include <cstdio>
#include <new>
namespace gp {
#ifndef GARTIC_GUEST
namespace {
void connectionBackground(Screen& s,bool stage){
    s.backdrop(stage,false);
}
void connectionPanel(Screen& s){
    s.rounded(8,10,240,178,7,ConnectionShadow);
    s.rounded(8,8,240,178,7,LightPanel,ConnectionEdge);
    s.rounded(10,10,236,174,6,Panel);
}
void connectionButton(Screen& s,int x,int y,int w,int h,const char* text,bool selected=false,bool enabled=true){
    s.rounded(x,y+2,w,h,6,Shadow);
    s.rounded(x,y,w,h,6,Panel,selected?Accent:Edge);
    for(int row=2;row<h-2;++row){
        int inset=row<5 || row>=h-5?3:2;
        s.rect(x+inset,y+row,w-2*inset,1,panelGradient(unsigned(row*14/h)));
    }
    const auto style=Screen::measure(text,TextStyle::Body)<=w-12?TextStyle::Body:TextStyle::Small;
    s.label(x+(w-Screen::measure(text,style))/2,y+(h-12)/2,text,style,enabled?Ink:Muted);
}
void connectionFooter(Screen& s,const char* text){
    s.rounded(10,163,236,21,4,ConnectionLight,ConnectionEdge);
    s.rect(11,165,234,7,ConnectionLight);s.rect(11,173,234,8,ConnectionMid);
    s.line(14,164,241,164,LightPanel);
    s.centerLabel(167,text,TextStyle::Body);
}
void connectionSpinner(Screen& s,int x,int y,uint32_t now){
    for(unsigned i=0;i<9;++i){
        const unsigned age=connectionDotAge(i,now);
        // Squares stay still. Brightness travels clockwise with a fading tail.
        uint8_t color=age==0?Ink:age==1?Accent:age==2?Muted:age==3?Edge:DarkAccent;
        if(i==4){const unsigned pulse=(now/100)%16;color=pulse<2 || pulse>=14?Muted:pulse<4 || pulse>=12?Edge:DarkAccent;}
        s.rect(x+int(i%3)*4,y+int(i/3)*4,3,3,color);
    }
}
void connectionSignal(Screen& s,unsigned level){
    level=std::min(level,3u);
    const uint8_t frame=level==0?uint8_t(7):level==1?uint8_t(5):uint8_t(8);
    s.rect(2,2,16,16,2);s.rect(3,3,14,14,White);
    s.rect(3,3,14,1,frame);s.rect(3,16,14,1,frame);
    // DS reception icon: antenna at left and three rising signal bars.
    s.rect(4,6,3,3,2);s.rect(5,7,1,1,frame);s.rect(5,9,1,6,2);
    for(unsigned i=0;i<3;++i){const int h=3+int(i)*3;s.rect(8+int(i)*3,15-h,2,h,i<level?uint8_t(2):uint8_t(9));}
}
}
void App::renderWiiImport(){
    connectionBackground(top,true);connectionBackground(bottom,false);connectionPanel(bottom);
    // No established link while scanning, associating, after an error, or
    // after receipt has stopped the radio. Never draw a fabricated full signal.
    connectionSignal(top,radio_.mode==Radio::Mode::WiiConnected?radio_.wiiInfo.signalLevel:0);
    if(page_==Page::WiiReceived){
        updateMiiPreview();bool live=false;
#ifdef __NDS__
        live=nativeMiiPreviewActive();
#endif
        if(!live && profilePreviewReady_)top.photo(128,186,160,draftPhoto_);
        bottom.centerLabel(57,"Received.",TextStyle::Body);
        connectionButton(bottom,66,128,124,30,"OK",true);
        if(!profilePreviewReady_)bottom.wrapped(23,87,"Preview unavailable. Choose OK to open the editor and try again.",210);
        return;
    }
    if(radio_.mode==Radio::Mode::Error){
        bottom.centerLabel(32,"Connection interrupted.",TextStyle::Body);
        const char* message=radio_.wii.stage==WiiMiiReceiver::Stage::Error?radio_.wii.error:
            "Could not connect to the Wii. Keep both consoles nearby and try again.";
        bottom.wrapped(24,66,message,208,Ink,13);
        connectionButton(bottom,87,128,82,29,"Retry",true);connectionFooter(bottom,"Back");return;
    }
    if(page_==Page::WiiScan){
        if(!radio_.roomCount){
            // Match the reference's six lines. Center every line separately;
            // label() gives every newline the same left edge.
            constexpr const char* lines[]={
                "Searching for a Wii console. In",
                "the Mii Channel, select Connect",
                "to DS. If that option is not shown,",
                "press the A, B, and 1 Buttons on",
                "the Wii Remote in that order, and",
                "then press and hold the 2 Button."
            };
            for(unsigned i=0;i<6;++i)bottom.centerLabel(29+int(i)*14,lines[i],TextStyle::Body);
            connectionSpinner(bottom,221,143,now_);connectionFooter(bottom,"Back");
        }else{
            bottom.centerLabel(16,"Select the user you",TextStyle::Body);bottom.centerLabel(30,"wish to connect to.",TextStyle::Body);
            const int start=selected_/3*3;
            for(int i=0;i<3;++i){const bool present=start+i<radio_.roomCount;
                connectionButton(bottom,26,48+i*34,204,29,present?radio_.rooms[start+i].name:"",present && start+i==selected_,present);
            }
            if(radio_.roomCount>3){char page[12];std::snprintf(page,sizeof(page),"%u / %u",unsigned(std::clamp(start/3+1,1,4)),unsigned((std::clamp(radio_.roomCount,1,12)+2)/3));bottom.label(207,153,page,TextStyle::Small,Muted);}
            connectionFooter(bottom,"Cancel");
        }
        return;
    }
    const auto stage=radio_.wii.stage;
    if(radio_.mode!=Radio::Mode::WiiConnected || stage==WiiMiiReceiver::Stage::Nickname || stage==WiiMiiReceiver::Stage::Off){
        bottom.centerLabel(56,"Connecting...",TextStyle::Body);connectionSpinner(bottom,122,107,now_);
    }else if(stage==WiiMiiReceiver::Stage::Waiting && !wiiLinkAcknowledged_){
        bottom.centerLabel(52,"Connected to",TextStyle::Body);bottom.centerLabel(69,wiiPeerName_,TextStyle::Body);
        connectionButton(bottom,66,128,124,30,"OK",true);
    }else{
        const bool waiting=stage==WiiMiiReceiver::Stage::Waiting;
        bottom.centerLabel(57,waiting?"Waiting for a Mii to be sent...":"Receiving...",TextStyle::Body);
        connectionSpinner(bottom,122,109,now_);
        const bool ending=stage==WiiMiiReceiver::Stage::Finishing || stage==WiiMiiReceiver::Stage::Closing;
        if(!ending)connectionFooter(bottom,"Cancel");
    }
}
void App::startWiiImport(){
#ifdef __NDS__
    endNativeMiiPreview();
#endif
    draftHead_.reset();profileDirty_=true;profilePreviewReady_=false;
    wiiLinkAcknowledged_=false;wiiPeerName_[0]=0;notice_[0]=0;selected_=0;
    radio_.startWii(name_,now_);page_=Page::WiiScan;
}
void App::cancelWiiImport(){
#ifdef __NDS__
    endNativeMiiPreview();
#endif
    draftHead_.reset();radio_.stop();page_=Page::AvatarMenu;selected_=2;notice_[0]=0;
}
void App::saveMii(){
    avatar_=avatarDraft_;photo_=draftPhoto_;
#ifdef __NDS__
    endNativeMiiPreview();
#endif
    miiStorage_.save(avatar_,photo_);home();std::snprintf(notice_,sizeof(notice_),"%s",miiStorage_.message());
}
void App::leaveMiiEditor(){
#ifdef __NDS__
    endNativeMiiPreview();
#endif
    miiExitDialog_=false;draftHead_.reset();avatarDraft_=avatar_;
    profileDirty_=true;profilePreviewReady_=false;notice_[0]=0;
    page_=Page::AvatarMenu;selected_=0;
}
void App::handleMiiExit(uint32_t down){
    if(down&KEY_B){miiExitDialog_=false;miiEditor_.invalidate();return;}
    if(down&KEY_UP)miiExitChoice_=uint8_t((miiExitChoice_+2)%3);
    if(down&KEY_DOWN)miiExitChoice_=uint8_t((miiExitChoice_+1)%3);
    bool choose=(down&KEY_A)!=0;
    for(int i=0;i<3;++i)if(hit(28,60+i*34,200,29)){miiExitChoice_=uint8_t(i);choose=true;}
    if(!choose)return;
    if(miiExitChoice_==2){miiExitDialog_=false;miiEditor_.invalidate();return;}
    if(miiExitChoice_==1){leaveMiiEditor();return;}
#ifdef __NDS__
    profilePreviewReady_=renderNativeMii(avatarDraft_,&draftPhoto_,nullptr);
#else
    updateMiiPreview();
#endif
    if(profilePreviewReady_)saveMii();
    else{
        miiExitDialog_=false;miiEditor_.invalidate();
        std::snprintf(notice_,sizeof(notice_),"Photo failed. Choose Exit, then Save to retry.");
    }
}
void App::renderMiiExit(){
    bottom.clear(DarkAccent);bottom.panel(12,17,232,162);
    bottom.centerLabel(28,"Save this avatar before leaving?",TextStyle::Body);
    constexpr const char* labels[]={"Save","Continue without saving","Cancel"};
    for(int i=0;i<3;++i)miiselection::button(bottom,28,60+i*34,200,29,labels[i],miiExitChoice_==i);
}
void App::updateMiiPreview(){
    const bool changed=profileDirty_;
    if(!profileDirty_)return;
    profileDirty_=false;
    if(!draftHead_)draftHead_.reset(new(std::nothrow) MiiHead);
    profilePreviewReady_=renderMiiPhoto(avatarDraft_,draftPhoto_);
    if(draftHead_ && !renderMiiHead(avatarDraft_,*draftHead_))draftHead_.reset();

    if(!profilePreviewReady_)std::snprintf(notice_,sizeof(notice_),"Preview failed. Change a feature to retry.");
    else if(changed)notice_[0]=0;
}
#endif
void App::handleProfile(uint32_t down,uint32_t held){
#ifdef GARTIC_GUEST
    (void)held;
#endif
    if(guest_ && page_!=Page::Presets){selectPreset();return;}
    if(page_==Page::Presets){
        if(down & KEY_LEFT)selected_=(selected_+5)%6;
        if(down & KEY_RIGHT)selected_=(selected_+1)%6;
        if(down & (KEY_UP|KEY_DOWN))selected_=(selected_+3)%6;
        for(int i=0;i<6;++i)if(hit(12+(i%3)*79,49+(i/3)*54,73,49))selected_=i;
        if((down & (KEY_A|KEY_START))||hit(153,163,91,22)){
            preset_=selected_;photo_=presetPhoto(unsigned(selected_));
#ifndef GARTIC_GUEST
            if(!guest_){avatar_=presetAvatar(unsigned(selected_));miiStorage_.save(avatar_,photo_);}
#endif
            if(guest_){guestProfileReady_=true;startScan(true);}else home();
        }
        if((down & KEY_B)||hit(12,163,91,22)){if(guest_)editName();else{page_=Page::AvatarMenu;selected_=0;}}
        return;
    }
#ifndef GARTIC_GUEST
    if(page_==Page::AvatarMenu){
        if(down & KEY_UP)selected_=(selected_+2)%3;
        if(down & KEY_DOWN)selected_=(selected_+1)%3;
        for(int i=0;i<3;++i)if(hit(16,25+i*43,224,35)){selected_=i;down|=KEY_A;}
        if(down & KEY_A){
            if(selected_==0){avatarDraft_=avatar_;miiEditor_.begin(avatarDraft_,true);miiExitDialog_=false;profileDirty_=true;selected_=0;page_=Page::AvatarEditor;}
            else if(selected_==1)selectPreset();
            else startWiiImport();
        }
        if((down & KEY_B)||hit(16,162,224,22))home();
    }else if(page_==Page::WiiScan || page_==Page::WiiReceive){
        const bool failed=radio_.mode==Radio::Mode::Error;
        const auto stage=radio_.wii.stage;
        const bool ending=page_==Page::WiiReceive && !failed &&
            (stage==WiiMiiReceiver::Stage::Finishing || stage==WiiMiiReceiver::Stage::Closing);
        if(ending)return;
        const bool cancelButton=page_==Page::WiiScan || failed ||
            (radio_.mode==Radio::Mode::WiiConnected && stage!=WiiMiiReceiver::Stage::Nickname && stage!=WiiMiiReceiver::Stage::Off &&
             !(stage==WiiMiiReceiver::Stage::Waiting && !wiiLinkAcknowledged_));
        if((down & KEY_B)||(cancelButton && hit(10,164,236,22))){cancelWiiImport();return;}
        if(failed){
            if((down & (KEY_A|KEY_X))||hit(87,128,82,29))startWiiImport();
            return;
        }
        if(page_==Page::WiiScan){
            if(!radio_.roomCount)return;
            if(down & KEY_UP)selected_=std::max(0,selected_-1);
            if(down & KEY_DOWN)selected_=std::min(radio_.roomCount-1,selected_+1);
            selected_=std::min(selected_,radio_.roomCount-1);
            int start=selected_/3*3;
            for(int i=0;i<3 && start+i<radio_.roomCount;++i)if(hit(26,48+i*34,204,29)){selected_=start+i;down|=KEY_A;}
            if(down & KEY_A){
                std::snprintf(wiiPeerName_,sizeof(wiiPeerName_),"%s",radio_.rooms[selected_].name);
                if(radio_.connectWii(selected_,now_)){wiiLinkAcknowledged_=false;page_=Page::WiiReceive;}
            }
        }else if(radio_.mode==Radio::Mode::WiiConnected && stage==WiiMiiReceiver::Stage::Waiting && !wiiLinkAcknowledged_){
            if((down & KEY_A)||hit(66,128,124,30))wiiLinkAcknowledged_=true;
        }
    }else if(page_==Page::WiiReceived){
        if(down & KEY_B){cancelWiiImport();return;}
        if((down & KEY_A)||hit(66,128,124,30)){
            page_=Page::AvatarEditor;notice_[0]=0;profileDirty_=true;
        }
    }else if(page_==Page::AvatarGender){
        // Retained for old navigation paths.
        avatarDraft_=avatar_;miiEditor_.begin(avatarDraft_,true);miiExitDialog_=false;profileDirty_=true;page_=Page::AvatarEditor;
    }else if(page_==Page::AvatarEditor){
        if(miiExitDialog_){handleMiiExit(down);return;}
        Avatar old=avatarDraft_;
        auto action=miiEditor_.input(avatarDraft_,down,held,click_,touchX_,touchY_,startX_,startY_);
        if(std::memcmp(&old,&avatarDraft_,sizeof(old)))profileDirty_=true;
        if(action==MiiEditor::Action::Exit){
            miiExitDialog_=true;miiExitChoice_=0;miiEditor_.invalidate();
            // A held touch from the editor cannot select a new modal button.
            startX_=startY_=-1;
        }
    }
#endif
}
void App::renderProfile(){
    if(page_==Page::Presets){
        if(guest_)top.title(true,name_);
        else{top.backdrop(true);top.centerLabel(12,"Choose a preset",TextStyle::Heading);top.photo(128,173,144,presetPhoto(unsigned(selected_)));}
        bottom.backdrop();bottom.centerLabel(13,"Select avatar",TextStyle::Heading);char guestName[12];std::snprintf(guestName,sizeof(guestName),"Guest %c",int('A'+selected_));bottom.centerLabel(32,guestName,TextStyle::Small,Muted);
        for(int i=0;i<6;++i){
            const int x=12+(i%3)*79,y=49+(i/3)*54;const bool chosen=selected_==i;
            bottom.rounded(x,y+1,73,49,6,Shadow);
            bottom.rounded(x,y,73,49,6,chosen?Background:LightPanel,chosen?Accent:Edge);
            if(chosen)bottom.rounded(x+1,y+1,71,47,5,Background,Accent);
            bottom.photoHead(x+36,y+24,43,presetPhoto(unsigned(i)),presetHeadRegion(unsigned(i)));
            if(chosen){bottom.ellipse(x+59,y+3,11,11,Accent);bottom.icon(x+64,y+8,Icon::Check,White,8);}
        }
        bottom.button(12,163,91,22,"Back");bottom.button(153,163,91,22,"Next",true);return;
    }
#ifndef GARTIC_GUEST
    if(page_==Page::WiiScan || page_==Page::WiiReceive || page_==Page::WiiReceived){renderWiiImport();return;}
    if(page_!=Page::AvatarEditor && page_!=Page::AvatarGender){top.backdrop(true,page_==Page::AvatarMenu);bottom.backdrop();}
    if(page_==Page::AvatarMenu){
        top.centerLabel(12,"Your avatar",TextStyle::Heading);top.photo(128,173,144,photo_);top.centerLabel(178,name_,TextStyle::Small,Muted);
        bottom.menuButton(16,25,224,35,"Edit avatar",Icon::Mii,selected_==0);bottom.menuButton(16,68,224,35,"Choose a preset",Icon::People,selected_==1);bottom.menuButton(16,111,224,35,"Import Wii Mii",Icon::Wireless,selected_==2);bottom.button(16,162,224,22,"Back");
    }else if(page_==Page::AvatarEditor || page_==Page::AvatarGender){
        updateMiiPreview();bool live=false;
#ifdef __NDS__
        live=nativeMiiPreviewActive();
#endif
        miiEditor_.draw(top,bottom,avatarDraft_,draftPhoto_,draftHead_.get(),live);
        if(miiExitDialog_)renderMiiExit();
        if(notice_[0]){top.rect(0,150,256,29,LightPanel);top.wrapped(8,154,notice_,240,Highlight);}
    }
#endif
}
}
