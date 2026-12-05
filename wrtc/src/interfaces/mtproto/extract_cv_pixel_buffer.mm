//
// Created by Lauren on 15/04/25.
//

#include <wrtc/interfaces/mtproto/extract_cv_pixel_buffer.hpp>
#include <sdk/objc/native/src/objc_frame_buffer.h>
#import <sdk/objc/components/video_frame_buffer/RTCCVPixelBuffer.h>

namespace wrtc::interfaces::mtproto {

    webrtc::scoped_refptr<webrtc::VideoFrameBuffer> extract_cv_pixel_buffer(void* data) {
        auto pixel_buffer = (CVPixelBufferRef) (void*) data;
        RTCCVPixelBuffer* wrapped = [[RTCCVPixelBuffer alloc] initWithPixelBuffer:pixel_buffer];
        auto buffer = webrtc::make_ref_counted<webrtc::ObjCFrameBuffer>(wrapped);
#if !__has_feature(objc_arc)
        [wrapped release];
#endif
        return buffer;
    }

} // wrtc::interfaces::mtproto
