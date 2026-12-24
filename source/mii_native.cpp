#include "mii_native.hpp"
#if defined(__NDS__) && !defined(GARTIC_GUEST)
namespace gp {
MiiNativeStats miiNativeStats{};
bool renderNativeMii(const Avatar& a,MiiPhoto* photo,MiiHead* head){
    return (!photo || renderMiiPhoto(a,*photo)) && (!head || renderMiiHead(a,*head));
}
bool renderNativeMiiPreview(const Avatar&,bool){return false;}
void serviceNativeMiiPreview(){}
void endNativeMiiPreview(){}
bool nativeMiiPreviewActive(){return false;}
}
#endif
