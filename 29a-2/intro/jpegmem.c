/*
 * jpegmem.c - decodes a JPEG held in memory.  The original (20bb0-20d69) is a wrapper over version 6 of the
 * IJG library with a memory data source; this one uses the Windows Imaging Component.
 */
#define COBJMACROS
#include <windows.h>
#include <wincodec.h>
#define POINT ExoPoint                  /* the engine has a type of that name too */
#include "exo.h"

/* 20bcc - 24 bit pixels come out as blue, green, red; NULL on errors */
u8 *Jpeg_Decode(const void *src, int size, int *width, int *height, int *gray)
{
    IWICImagingFactory *factory = NULL;
    IWICStream *stream = NULL;
    IWICBitmapDecoder *decoder = NULL;
    IWICBitmapFrameDecode *frame = NULL;
    IWICBitmapSource *source = NULL;
    WICPixelFormatGUID format;
    UINT w = 0, h = 0, stride;
    u8 *pixels = NULL;

    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    if (FAILED(CoCreateInstance(&CLSID_WICImagingFactory, NULL, CLSCTX_INPROC_SERVER, &IID_IWICImagingFactory,
                                (void **)&factory)))
        return NULL;
    if (SUCCEEDED(IWICImagingFactory_CreateStream(factory, &stream)) &&
        SUCCEEDED(IWICStream_InitializeFromMemory(stream, (BYTE *)src, size)) &&
        SUCCEEDED(IWICImagingFactory_CreateDecoderFromStream(factory, (IStream *)stream, NULL,
                                                             WICDecodeMetadataCacheOnDemand, &decoder)) &&
        SUCCEEDED(IWICBitmapDecoder_GetFrame(decoder, 0, &frame)) &&
        SUCCEEDED(IWICBitmapFrameDecode_GetPixelFormat(frame, &format)) &&
        SUCCEEDED(IWICBitmapFrameDecode_GetSize(frame, &w, &h))) {
        *gray = IsEqualGUID(&format, &GUID_WICPixelFormat8bppGray);
        *width = w;
        *height = h;
        stride = *gray ? w : w * 3;
        if (SUCCEEDED(WICConvertBitmapSource(*gray ? &GUID_WICPixelFormat8bppGray : &GUID_WICPixelFormat24bppBGR,
                                             (IWICBitmapSource *)frame, &source))) {
            pixels = (u8 *)malloc(h * stride);
            if (pixels && FAILED(IWICBitmapSource_CopyPixels(source, NULL, stride, h * stride, pixels))) {
                free(pixels);
                pixels = NULL;
            }
        }
    }
    if (source) IWICBitmapSource_Release(source);
    if (frame) IWICBitmapFrameDecode_Release(frame);
    if (decoder) IWICBitmapDecoder_Release(decoder);
    if (stream) IWICStream_Release(stream);
    IWICImagingFactory_Release(factory);
    return pixels;
}
