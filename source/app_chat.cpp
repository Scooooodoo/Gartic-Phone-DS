#include "app.hpp"
#include "chat_art.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
namespace gp {
namespace {
constexpr int LogTop=36,TextWidth=174,MessageGap=5,ScrollStep=35,MessageLine=14,MessageRows=12;
constexpr int ReactionLift=22,ReactionStep=25;
constexpr ChatReaction ReactionOrder[]={ChatReaction::Heart,ChatReaction::ThumbsUp,ChatReaction::ThumbsDown,ChatReaction::Haha,ChatReaction::MiddleFinger};
static_assert(sizeof(ReactionOrder)/sizeof(ReactionOrder[0])==CHAT_REACTIONS);
constexpr int PickerLeft=24,PickerWidth=208,ChoiceLeft=PickerLeft+4,ChoiceWidth=(PickerWidth-8)/CHAT_REACTIONS;
int logBottom(const Session& session){return session.chatSending() || session.chatFailed() || session.reactionSending() || session.reactionFailed()?139:151;}
void reactionIcon(Screen& screen,int x,int y,ChatReaction reaction,int size=18,bool white=false){
    unsigned index=reaction==ChatReaction::Heart?0:reaction==ChatReaction::ThumbsUp?(white?4:1):reaction==ChatReaction::ThumbsDown?(white?5:2):reaction==ChatReaction::MiddleFinger?6:3;
    if(size==24)index+=chatart::SpritesPerSize;
    const auto& art=chatart::Sprites[index];unsigned pos=0;
    for(unsigned at=art.offset;at<unsigned(art.offset)+art.length;at+=2){
        unsigned remaining=chatart::Runs[at];const uint8_t color=chatart::Runs[at+1];
        while(remaining){const unsigned column=pos%art.size,span=std::min(remaining,unsigned(art.size)-column);
            if(color)screen.rect(x-art.size/2+int(column),y-art.size/2+int(pos/art.size),int(span),1,color);
            remaining-=span;pos+=span;
        }
    }
}
void reactionBubbles(Screen& screen,const Session& session,const ChatMessage& message,int y){
    unsigned kinds=0;for(auto reaction:ReactionOrder)kinds+=reactionCount(message,reaction)!=0;
    int x=222-int(kinds-1)*ReactionStep;const auto mine=session.ownReaction(message);
    for(auto reaction:ReactionOrder){const unsigned total=reactionCount(message,reaction);if(!total)continue;
        const bool own=mine==reaction;const uint8_t fill=own?chatart::Blue:chatart::Pill;
        if(x==222){screen.ellipse(230,y+20,7,7,fill);screen.ellipse(239,y+29,3,3,fill);}
        screen.ellipse(x-13,y,26,26,own?chatart::Blue:chatart::PillEdge);
        screen.ellipse(x-12,y+1,24,24,fill);reactionIcon(screen,x,y+12,reaction,18,own);
        if(total>1){screen.ellipse(x+3,y+15,11,11,fill);
            char number[2]{char('0'+total),0};screen.label(x+6,y+16,number,TextStyle::Compact,White);}
        x+=ReactionStep;
    }
}
int lines(const char* text,char out[MessageRows][CHAT_LIMIT+1],int width){
    int n=0;
    while(*text && n<MessageRows){
        unsigned used=0,space=0;
        while(text[used]){
            out[n][used]=text[used];out[n][used+1]=0;
            if(Screen::measure(out[n],TextStyle::Small)>width){out[n][used]=0;break;}
            if(text[used]==' ')space=used;
            ++used;
        }
        if(text[used] && space){used=space;out[n][used]=0;}
        if(!used){out[n][0]=*text;out[n][1]=0;used=1;}
        text+=used;while(*text==' ')++text;++n;
    }
    return n;
}
void icon(Screen& screen,const ChatMessage& message,int x,int y,int top=0,int bottom=192){
    if(!message.iconReady){screen.icon(x+7,y+7,Icon::Face,Muted,12);return;}
    for(unsigned row=0;row<CHAT_ICON;++row)if(y+int(row)>=top && y+int(row)<bottom)
        for(unsigned col=0;col<CHAT_ICON;++col){
            uint8_t c=message.icon[row*CHAT_ICON+col];if(c)screen.pixels[(y+int(row))*256+x+int(col)]=c;
        }
}
int thumbHeight(int viewport,int total){return total>viewport?std::max(18,viewport*viewport/total):viewport;}
}
void App::refreshChatLayout(){
    if(chatLayoutSerial_==session_.chatRevision() && chatLayoutCount_==session_.chatCount())return;
    uint32_t anchor=0;int anchorY=0,base=logBottom(session_)+chatScroll_;
    if(chatOpen_ && chatScroll_)for(int i=int(chatLayoutCount_)-1;i>=0;--i){
        const int y=base-chatHeights_[i];base=y-MessageGap;
        if(y<logBottom(session_) && y+chatHeights_[i]>LogTop){anchor=chatLayoutIds_[i];anchorY=y;}
    }
    chatLayoutSerial_=session_.chatRevision();chatLayoutCount_=uint8_t(session_.chatCount());chatHeight_=0;
    for(unsigned i=0;i<chatLayoutCount_;++i){char rows[MessageRows][CHAT_LIMIT+1]{};
        const auto& message=*session_.chatMessage(i);chatLayoutIds_[i]=message.id;
        chatHeights_[i]=uint16_t(20+lines(message.text,rows,TextWidth)*MessageLine+(hasReactions(message)?ReactionLift:0));
        chatHeight_+=chatHeights_[i]+MessageGap;
    }
    if(chatHeight_)chatHeight_-=MessageGap;
    if(anchor && session_.chatById(anchor))chatScroll_+=anchorY-chatMessageTop(anchor);
    chatScroll_=std::clamp(chatScroll_,0,chatMaxScroll());
}
int App::chatMaxScroll()const{return std::max(0,chatHeight_-(logBottom(session_)-LogTop));}
int App::chatMessageTop(uint32_t id)const{
    int base=logBottom(session_)+chatScroll_;
    for(int i=int(chatLayoutCount_)-1;i>=0;--i){const int y=base-chatHeights_[i];base=y-MessageGap;if(chatLayoutIds_[i]==id)return y;}
    return LogTop;
}
uint32_t App::chatMessageAt(int x,int y)const{
    if(y<LogTop || y>=logBottom(session_) || x>=240)return 0;
    int base=logBottom(session_)+chatScroll_;
    for(int i=int(session_.chatCount())-1;i>=0;--i){const int top=base-chatHeights_[i];base=top-MessageGap;
        const auto& message=*session_.chatMessage(unsigned(i));const int left=session_.ownChat(message)?44:28;
        const int lift=hasReactions(message)?ReactionLift:0;
        if(inside(x,y,left,top+lift,234-left,chatHeights_[i]-lift))return message.id;
        if(lift){unsigned kinds=0;for(auto reaction:ReactionOrder)kinds+=reactionCount(message,reaction)!=0;
            if(inside(x,y,209-int(kinds-1)*ReactionStep,top,28+int(kinds-1)*ReactionStep,26))return message.id;}
    }
    return 0;
}
void App::chooseChatReaction(unsigned index){
    const auto* message=session_.chatById(chatReactionId_);
    if(index>=CHAT_REACTIONS || !message){chatReactionId_=0;return;}
    const ChatReaction reaction=ReactionOrder[index];
    if(session_.sendChatReaction(message->id,session_.ownReaction(*message)==reaction?ChatReaction::None:reaction)){
        chatReactionId_=chatPressId_=0;chatReactionAwaitRelease_=false;
    }
}
void App::updateChat(){
    if(page_!=Page::Game || !session_.chatAvailable()){
        chatOpen_=chatCompose_=chatDragging_=false;chatToast_=0;
        chatPressId_=chatReactionId_=0;chatReactionAwaitRelease_=false;
        if(session_.state==State::Offline){chatSeen_=0;chatUnread_=0;chatLayoutSerial_=0;chatLayoutCount_=0;chatHeight_=0;}
        return;
    }
    refreshChatLayout();
    for(unsigned i=0;i<session_.chatCount();++i){const auto& message=*session_.chatMessage(i);
        if(chatSeen_ && int32_t(message.id-chatSeen_)<=0)continue;
        if(!session_.ownChat(message)){
            if(!chatOpen_)chatUnread_=uint8_t(std::min(99,int(chatUnread_)+1));
            chatToast_=message.id;chatToastAt_=now_;
        }
    }
    chatScroll_=std::clamp(chatScroll_,0,chatMaxScroll());chatSeen_=session_.chatSerial();
    if(chatOpen_)chatUnread_=0;
    if(chatReactionId_ && !session_.chatById(chatReactionId_))chatReactionId_=0;
}
bool App::handleChat(uint32_t down,uint32_t held,uint32_t up){
    if(page_!=Page::Game || !session_.chatAvailable())return false;
    const bool toast=chatToast_ && now_-chatToastAt_<3500;
    if(!chatOpen_){
        if((down&KEY_R) || hit(guestSignalHeader()?164:184,10,60,20) || (toast && hit(8,34,240,32))){
            chatOpen_=true;chatCompose_=chatDragging_=false;chatUnread_=0;chatScroll_=0;chatToast_=0;shifted_=symbols_=false;keyFocus_=0;return true;
        }
        return false;
    }
    if(chatCompose_){
        if((down&KEY_SELECT)||hit(guestSignalHeader()?180:200,8,44,18)){chatCompose_=false;return true;}
        handleKeyboard(down);return true;
    }
    refreshChatLayout();const int maximum=chatMaxScroll(),height=logBottom(session_)-LogTop;
    if(chatReactionId_){
        if(!session_.chatById(chatReactionId_)){chatReactionId_=0;return true;}
        if(down&(KEY_B|KEY_R)){chatReactionId_=0;chatReactionAwaitRelease_=false;return true;}
        if(chatReactionAwaitRelease_){if((up&KEY_TOUCH) || !(held&KEY_TOUCH))chatReactionAwaitRelease_=false;return true;}
        if(down&KEY_LEFT)chatReactionFocus_=uint8_t((chatReactionFocus_+CHAT_REACTIONS-1)%CHAT_REACTIONS);
        if(down&KEY_RIGHT)chatReactionFocus_=uint8_t((chatReactionFocus_+1)%CHAT_REACTIONS);
        if(down&KEY_A){chooseChatReaction(chatReactionFocus_);return true;}
        if(held&KEY_TOUCH)for(unsigned i=0;i<CHAT_REACTIONS;++i)if(inside(touchX_,touchY_,ChoiceLeft+int(i)*ChoiceWidth,chatReactionY_+2,ChoiceWidth,32))chatReactionFocus_=uint8_t(i);
        if(up&KEY_TOUCH){for(unsigned i=0;i<CHAT_REACTIONS;++i)if(hit(ChoiceLeft+int(i)*ChoiceWidth,chatReactionY_+2,ChoiceWidth,32)){chooseChatReaction(i);return true;}chatReactionId_=0;}
        return true;
    }
    if(chatDragging_){
        if(chatPressId_){
            const bool stationary=std::abs(touchX_-chatPressX_)<=5 && std::abs(touchY_-chatPressY_)<=5;
            if((held&KEY_TOUCH) && stationary && chatMessageAt(touchX_,touchY_)==chatPressId_){
                if(now_-chatPressAt_>=500){
                    chatReactionId_=chatPressId_;chatReactionFocus_=0;
                    if(const auto* message=session_.chatById(chatReactionId_))for(unsigned i=0;i<CHAT_REACTIONS;++i)
                        if(session_.ownReaction(*message)==ReactionOrder[i])chatReactionFocus_=uint8_t(i);
                    chatReactionY_=std::clamp(chatMessageTop(chatReactionId_)-44,LogTop+2,logBottom(session_)-56);
                    chatReactionAwaitRelease_=true;chatDragging_=false;chatPressId_=0;
                }
                return true;
            }
            if((up&KEY_TOUCH) && stationary){chatPressId_=0;chatDragging_=false;return true;}
            chatPressId_=0;
        }
        if((held&KEY_TOUCH) || (up&KEY_TOUCH)){
            if(chatBarDrag_){const int range=height-thumbHeight(height,chatHeight_);
                if(range>0)chatScroll_=maximum-std::clamp(touchY_-chatGrabY_-LogTop,0,range)*maximum/range;
            }else chatScroll_=std::clamp(chatScroll_+touchY_-chatDragY_,0,maximum);
            chatDragY_=touchY_;
        }
        if((up&KEY_TOUCH) || !(held&KEY_TOUCH))chatDragging_=false;
        return true;
    }
    if((down&KEY_TOUCH) && inside(touchX_,touchY_,4,LogTop,252,height)){
        chatDragging_=true;chatBarDrag_=touchX_>=240;chatDragY_=touchY_;
        chatPressId_=chatBarDrag_?0:chatMessageAt(touchX_,touchY_);chatPressAt_=now_;chatPressX_=touchX_;chatPressY_=touchY_;
        if(chatBarDrag_ && maximum){
            int thumb=thumbHeight(height,chatHeight_),y=LogTop+(maximum-chatScroll_)*(height-thumb)/maximum;
            if(touchY_>=y && touchY_<y+thumb)chatGrabY_=touchY_-y;
            else{chatGrabY_=thumb/2;chatScroll_=maximum-std::clamp(touchY_-chatGrabY_-LogTop,0,height-thumb)*maximum/(height-thumb);}
        }
        return true;
    }
    if((down&(KEY_B|KEY_R)) || hit(12,10,58,20)){chatOpen_=false;chatPressId_=chatReactionId_=0;return true;}
    if((down&(KEY_UP|KEY_L))||hit(12,160,43,24))chatScroll_=std::min(maximum,chatScroll_+ScrollStep);
    if((down&KEY_DOWN)||hit(59,160,47,24))chatScroll_=std::max(0,chatScroll_-ScrollStep);
    if((down&(KEY_A|KEY_START)) || hit(112,160,132,24)){
        chatCompose_=true;shifted_=symbols_=false;keyFocus_=0;
    }
    return true;
}
void App::renderChat(){
    if(!session_.chatAvailable() || modeChoicePopup_)return;
    char label[48];
    if(!chatOpen_){
        if(chatUnread_)std::snprintf(label,sizeof(label),"Chat %u",unsigned(chatUnread_));else std::strcpy(label,"Chat");
        // Leave two white rows between the button shadow and the lobby roster.
        // Retain the original 20-pixel touch target in handleChat().
        bottom.button(guestSignalHeader()?164:184,10,60,18,label);
        if(chatToast_ && now_-chatToastAt_<3500){
            for(unsigned i=0;i<session_.chatCount();++i){const auto& message=*session_.chatMessage(i);if(message.id!=chatToast_)continue;
                bottom.rounded(8,34,240,32,5,ChatReceived,ChatReceivedEdge);icon(bottom,message,14,43);
                bottom.text(35,37,message.name);std::snprintf(label,sizeof(label),"%.44s",message.text);
                size_t n=std::strlen(label);bool clipped=n<std::strlen(message.text);
                while(n && Screen::measure(label)+(clipped?Screen::measure("..."):0)>205){label[--n]=0;clipped=true;}
                if(clipped)std::strcat(label,"...");
                bottom.text(35,51,label,Ink);break;
            }
        }
        return;
    }
    if(chatCompose_){
        drawKeyboard();bottom.rounded(8,4,240,50,4,Panel,Edge);
        std::snprintf(label,sizeof(label),"Message %u/%u",unsigned(std::strlen(chatDraft_)),CHAT_LIMIT);bottom.text(16,10,label,Muted);
        bottom.button(guestSignalHeader()?180:200,8,44,18,"Log");
        bottom.textBox(16,29,chatDraft_,224,25);return;
    }
    refreshChatLayout();chatScroll_=std::clamp(chatScroll_,0,chatMaxScroll());
    bottom.backdrop();bottom.button(12,10,58,20,"Back");bottom.centerLabel(14,"Room chat",TextStyle::Button);
    bottom.label(188,15,guestSignalHeader()?"16":"Latest 16",TextStyle::Small,Muted);
    const int end=logBottom(session_),viewport=end-LogTop;int base=end+chatScroll_;const unsigned count=session_.chatCount();
    if(!count){bottom.panel(18,56,218,62);bottom.centerLabel(70,"No messages yet",TextStyle::Button);bottom.centerLabel(94,"Choose New message to chat",TextStyle::Small,Muted);}
    bottom.clipVertical(LogTop,end);
    for(int i=int(count)-1;i>=0;--i){
        const auto& message=*session_.chatMessage(unsigned(i));const int rowHeight=chatHeights_[i],rowY=base-rowHeight;base=rowY-MessageGap;
        const int lift=hasReactions(message)?ReactionLift:0,height=rowHeight-lift,y=rowY+lift;
        if(rowY>=end)continue;
        if(rowY+rowHeight<=LogTop)break;
        char rows[MessageRows][CHAT_LIMIT+1]{};const int n=lines(message.text,rows,TextWidth);
        const bool own=session_.ownChat(message);const int x=own?44:28,w=own?190:206;
        const uint8_t fill=own?ChatSent:ChatReceived,text=own?White:Ink;
        const uint8_t border=own?ChatSentEdge:ChatReceivedEdge;
        bottom.rounded(x,y,w,height,9,fill,border);
        // A small curved tail grows from the lower corner, mirrored for the
        // sender. Keep it inside the row's height so scrolling clips cleanly.
        const int edge=own?x+w-1:x,dir=own?1:-1,base=y+height-1;
        const int tail[]={edge-4*dir,base-12,edge,base-8,edge,base-5,
            edge+2*dir,base-2,edge+5*dir,base,edge+2*dir,base,
            edge-3*dir,base-2,edge-7*dir,base-7};
        // Paint the join with the bubble's fill; an outlined polygon would
        // leave a dark triangular seam inside the message.
        bottom.polygon(tail,8,fill);
        bottom.line(edge,base-5,edge+2*dir,base-2,border);
        bottom.line(edge+2*dir,base-2,edge+5*dir,base,border);
        bottom.line(edge+2*dir,base,edge+5*dir,base,border);
        if(!own)icon(bottom,message,7,y+4,LogTop,end);
        bottom.text(x+8,y+4,own?"You":message.name,text);
        for(int row=0;row<n;++row)bottom.text(x+8,y+18+row*MessageLine,rows[row],text);
        if(lift)reactionBubbles(bottom,session_,message,rowY);
    }
    bottom.resetClip();
    const int maximum=chatMaxScroll(),thumb=thumbHeight(viewport,chatHeight_);
    bottom.rounded(244,LogTop,8,viewport,3,ChatReceived);
    int thumbY=LogTop+(maximum?(maximum-chatScroll_)*(viewport-thumb)/maximum:0);
    bottom.rounded(244,thumbY,8,thumb,3,maximum?Muted:Edge);
    bottom.button(12,160,43,24,"Older",false,chatScroll_<maximum);
    bottom.button(59,160,47,24,"Newer",false,chatScroll_!=0);
    bottom.button(112,160,132,24,"New message",true);
    if(session_.chatSending() || session_.chatFailed() || session_.reactionSending() || session_.reactionFailed()){
        const char* status=session_.reactionFailed()?"Reaction was not sent. Try again.":session_.chatFailed()?"Message was not sent. Try again.":session_.reactionSending()?"Sending reaction...":"Sending...";
        bottom.rect(8,142,240,14,Panel);bottom.centerLabel(143,status,TextStyle::Small,Muted);
    }
    if(session_.chatById(chatReactionId_)){
        const int y=chatReactionY_;
        bottom.ellipse(216,y+29,18,18,chatart::Pill);bottom.ellipse(233,y+45,6,6,chatart::Pill);bottom.ellipse(240,y+53,3,3,chatart::Pill);
        bottom.rounded(PickerLeft,y+1,PickerWidth,36,18,chatart::Pill);bottom.rounded(PickerLeft,y,PickerWidth,36,18,chatart::Pill,chatart::PillEdge);
        for(unsigned i=0;i<CHAT_REACTIONS;++i){
            const int x=ChoiceLeft+int(i)*ChoiceWidth+ChoiceWidth/2;
            if(i==chatReactionFocus_)bottom.ellipse(x-15,y+3,30,30,chatart::Focus);
            reactionIcon(bottom,x,y+18,ReactionOrder[i],24);
        }
    }
}
}
