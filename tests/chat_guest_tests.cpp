#include "fake_radio.hpp"
#include "keyboard.hpp"
#include "session_messages.hpp"
#include <cassert>
#include <cstdio>
#include <memory>
#include <string>
using namespace gp;
int main(){
    fake::reset();auto app=std::make_unique<App>();app->initialize(true);assert(app->guest_);
    auto& a=*app;auto& s=a.session_;s.beginClient("Guest",1);s.state=State::Lobby;s.slot=1;s.count=2;
    for(unsigned i=0;i<2;++i){s.players[i].active=true;s.players[i].photoId=presetPhotoId(i);s.photos_[i]=presetPhoto(i);s.photoHave_[i]=true;}
    std::strcpy(s.players[0].name,"Host");std::strcpy(s.players[1].name,"Guest");a.page_=App::Page::Game;a.now_=2;
    assert(s.appendChat(1,0,presetPhotoId(0),0,s.players[0].name,"Hello, downloaded guest!"));a.updateChat();assert(a.chatUnread_==1 && a.chatToast_==1);
    a.renderChat();assert(a.handleChat(KEY_R) && a.chatOpen_ && !a.chatUnread_);assert(a.handleChat(KEY_START) && a.chatCompose_);
    std::strcpy(a.input_,"Unrelated game response");std::string expected;
    for(unsigned i=0;i<CHAT_LIMIT+2;++i){char c=char(32+i%95);bool upper=c>='A'&&c<='Z';char value=upper?char(c-'A'+'a'):c;Key keys[KEYBOARD_MAX_KEYS];int found=-1;
        for(bool symbols:{false,true}){int count=keyboardKeys(keys,symbols);for(int j=0;j<count;++j)if(keys[j].action==KeyAction::Character && keys[j].value==value){a.symbols_=symbols;found=j;break;}if(found>=0)break;}
        assert(found>=0);a.shifted_=upper;a.keyFocus_=found;a.click_=false;a.handleChat(KEY_A);if(i<CHAT_LIMIT)expected+=c;assert(expected==a.chatDraft_);
    }
    assert(!std::strcmp(a.input_,"Unrelated game response"));a.renderChat();a.handleChat(KEY_SELECT);assert(!a.chatCompose_ && a.chatOpen_ && expected==a.chatDraft_);
    a.handleChat(KEY_A);assert(a.chatCompose_);a.handleChat(KEY_START);assert(!a.chatCompose_ && !a.chatDraft_[0] && s.chatSending() && expected==s.chat_->outgoing);
    uint8_t ack[]={sessionwire::ChatAck,0,0,1};write16(ack+1,s.chat_->outgoingId);s.received(0,ack,sizeof(ack));assert(!s.chatSending());
    assert(s.appendChat(2,s.chatIdentity_,presetPhotoId(1),1,s.players[1].name,expected.c_str()));a.updateChat();a.renderChat();assert(s.ownChat(*s.chatMessage(1)));
    a.handleChat(KEY_B);assert(!a.chatOpen_ && s.state==State::Lobby);s.state=State::Playing;a.updateChat();assert(!a.handleChat(KEY_R) && !a.chatOpen_);
    s.state=State::Lobby;a.updateChat();a.handleChat(KEY_R);a.chatScroll_=0;a.renderChat();
    auto touch=[&](uint32_t down,uint32_t held,uint32_t up,int x,int y){a.now_+=17;a.touchX_=x;a.touchY_=y;if(down&KEY_TOUCH){a.startX_=x;a.startY_=y;}a.click_=up&KEY_TOUCH;assert(a.handleChat(down,held,up));a.renderChat();a.click_=false;};
    touch(KEY_TOUCH,KEY_TOUCH,0,100,120);for(int i=0;i<32;++i)touch(0,KEY_TOUCH,0,100,120);
    assert(a.chatReactionId_==2 && a.chatReactionAwaitRelease_);touch(0,0,KEY_TOUCH,100,120);assert(a.chatReactionId_==2);
    int choiceY=a.chatReactionY_+18;touch(KEY_TOUCH,KEY_TOUCH,0,128,choiceY);touch(0,0,KEY_TOUCH,128,choiceY);
    assert(s.reactionSending() && !a.chatReactionId_ && s.chat_->reactionOutgoing==ChatReaction::ThumbsDown);
    uint8_t reactionAck[]={sessionwire::ReactionAck,0,0,1};write16(reactionAck+1,s.chat_->reactionOutgoingId);s.received(0,reactionAck,sizeof(reactionAck));assert(!s.reactionSending());
    // The rightmost choice is reachable through the real downloaded UI.
    touch(KEY_TOUCH,KEY_TOUCH,0,100,120);for(int i=0;i<32;++i)touch(0,KEY_TOUCH,0,100,120);
    assert(a.chatReactionId_==2);touch(0,0,KEY_TOUCH,100,120);
    choiceY=a.chatReactionY_+18;touch(KEY_TOUCH,KEY_TOUCH,0,208,choiceY);touch(0,0,KEY_TOUCH,208,choiceY);
    assert(s.reactionSending() && !a.chatReactionId_ && s.chat_->reactionOutgoing==ChatReaction::MiddleFinger);
    write16(reactionAck+1,s.chat_->reactionOutgoingId);s.received(0,reactionAck,sizeof(reactionAck));assert(!s.reactionSending());
    touch(KEY_TOUCH,KEY_TOUCH,0,100,100);touch(0,KEY_TOUCH,0,100,130);for(int i=0;i<32;++i)touch(0,KEY_TOUCH,0,100,130);touch(0,0,KEY_TOUCH,100,130);assert(!a.chatReactionId_);
    std::puts("PASS compiled Download Play reactions: stylus hold picker, release capture, fifth middle-finger choice and drag cancellation");
    std::puts("PASS compiled Download Play App: chat notification/log, complete printable keyboard, 96-character bound, preserved draft/game input, Send acknowledgment, own bubble and drawing-phase exclusion");
}
