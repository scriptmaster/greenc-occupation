/*
 ** browser_callback_win32.h - 0 declarations.
 ** Supplies typed IUnknown methods for a WebView2 callback that owns browser state.
 ** See also: browser_internal_win32.h, browser_start_win32.c, browser_events_win32.c.
 */

#pragma once

#include "browser_internal_win32.h"

#define BROWSER_CALLBACK(name, interface_type, ...)                                            \
    typedef struct name {                                                                     \
        interface_type interface_value;                                                       \
        volatile LONG references;                                                             \
        occupation_browser* browser;                                                          \
    } name;                                                                                   \
    static ULONG STDMETHODCALLTYPE name##_add_ref(interface_type* self) {                     \
        return (ULONG)InterlockedIncrement(&((name*)self)->references);                         \
    }                                                                                         \
    static ULONG STDMETHODCALLTYPE name##_release(interface_type* self) {                     \
        name* callback = (name*)self;                                                          \
        LONG count = InterlockedDecrement(&callback->references);                               \
        if (count == 0) {                                                                     \
            browser_release(callback->browser);                                               \
            free(callback);                                                                   \
        }                                                                                     \
                                                                                              \
        return (ULONG)count;                                                                  \
    }                                                                                         \
    static HRESULT STDMETHODCALLTYPE name##_query(interface_type* self, REFIID id, void** out) { \
        static const IID expected = { __VA_ARGS__ };                                           \
        if (!out) {                                                                           \
            return E_POINTER;                                                                 \
        }                                                                                     \
        *out = NULL;                                                                          \
        if (!IsEqualIID(id, &IID_IUnknown) && !IsEqualIID(id, &expected)) {                     \
            return E_NOINTERFACE;                                                             \
        }                                                                                     \
                                                                                              \
        *out = self;                                                                          \
        name##_add_ref(self);                                                                 \
                                                                                              \
        return S_OK;                                                                          \
    }

/* The COM interface is the first field, so its address is also the callback address. */
#define BROWSER_CALLBACK_FACTORY(name, interface_type, invoke)                                 \
    static interface_type* name##_create(occupation_browser* browser) {                        \
        static interface_type##Vtbl vtable = {                                                 \
            name##_query, name##_add_ref, name##_release, invoke                                 \
        };                                                                                    \
        name* callback = calloc(1, sizeof(*callback));                                          \
        if (!callback) {                                                                      \
            return NULL;                                                                      \
        }                                                                                     \
                                                                                              \
        callback->interface_value.lpVtbl = &vtable;                                             \
        callback->references = 1;                                                             \
        callback->browser = browser;                                                         \
        browser_retain(browser);                                                              \
                                                                                              \
        return &callback->interface_value;                                                     \
    }

#define BROWSER_SUBSCRIBE(callback, interface_type, add_handler, receiver, browser, event)      \
    do {                                                                                      \
        interface_type* handler = callback##_create(browser);                                 \
        HRESULT result;                                                                       \
        if (!handler) {                                                                       \
            return E_OUTOFMEMORY;                                                              \
        }                                                                                     \
                                                                                              \
        result = add_handler(receiver, handler, &(browser)->event##_token);                   \
        interface_type##_Release(handler);                                                    \
        if (FAILED(result)) {                                                                 \
            return result;                                                                    \
        }                                                                                     \
                                                                                              \
        (browser)->event##_connected = true;                                                  \
    } while (0)
