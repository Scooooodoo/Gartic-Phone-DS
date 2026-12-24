#include "app.hpp"
namespace gp {
bool App::guestSignalHeader()const{
    return !session_.host && (page_==Page::Search || page_==Page::Linking || page_==Page::Game ||
        page_==Page::Settings || page_==Page::GuestReconnect);
}
void App::renderGuestSignal(){
    if(!guestSignalHeader())return;
    // The overlay never enters the canvas or exported pixels. Hide it during
    // an ink stroke so the complete canvas remains visible under the stylus.
    if(page_==Page::Game && session_.state==State::Playing && session_.taskKind()==EntryKind::Image && stroke_)return;
    bottom.signal(232,12,radio_.signalLevel());
}
}
