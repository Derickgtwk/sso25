// mic <plain|usage|auhal|aggregate>: plays silence on the default output, and says what happened. Not kept in the repository.
#import <Cocoa/Cocoa.h>
#import <CoreAudio/CoreAudio.h>
#import <AudioUnit/AudioUnit.h>
#include <atomic>
#include <string>
#include <vector>
static std::atomic<int> calls { 0 }, inputs { -1 };
static OSStatus proc (AudioObjectID, const AudioTimeStamp*, const AudioBufferList* in, const AudioTimeStamp*, AudioBufferList* out, const AudioTimeStamp*, void*)
{ ++calls; inputs = in != nullptr ? (int) in->mNumberBuffers * (in->mNumberBuffers && in->mBuffers[0].mData ? 10 : 1) : 0; for (UInt32 i = 0; i < out->mNumberBuffers; ++i) memset (out->mBuffers[i].mData, 0, out->mBuffers[i].mDataByteSize); return noErr; }
static OSStatus render (void*, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32, AudioBufferList* d) { ++calls; for (UInt32 i = 0; i < d->mNumberBuffers; ++i) memset (d->mBuffers[i].mData, 0, d->mBuffers[i].mDataByteSize); return noErr; }
static AudioObjectPropertyAddress at (UInt32 sel, UInt32 scope = kAudioObjectPropertyScopeGlobal) { return { sel, scope, kAudioObjectPropertyElementMain }; }
int main (int, char**)
{
    @autoreleasepool {
        [NSApplication sharedApplication];
        NSString* name = [[NSBundle mainBundle] infoDictionary][@"Kind"]; std::string kind = name.UTF8String;
        FILE* log = fopen ([[NSString stringWithFormat: @"/tmp/mic-%@.txt", [[NSBundle mainBundle] bundleIdentifier]] UTF8String], "w");
        AudioObjectID dev = 0; UInt32 n = sizeof dev; auto a = at (kAudioHardwarePropertyDefaultOutputDevice);
        AudioObjectGetPropertyData (kAudioObjectSystemObject, &a, 0, nullptr, &n, &dev);
        a = at (kAudioDevicePropertyStreams, kAudioObjectPropertyScopeInput); n = 0; AudioObjectGetPropertyDataSize (dev, &a, 0, nullptr, &n); const UInt32 inStreams = n / sizeof (AudioStreamID);
        fprintf (log, "device %u with %u input streams; ", dev, inStreams); fflush (log);
        const auto t0 = CFAbsoluteTimeGetCurrent();
        dispatch_async (dispatch_get_global_queue (0, 0), ^{
            OSStatus e1 = 0, e2 = 0, e3 = 0;
            if (kind == "auhal")
            {
                AudioComponentDescription d { kAudioUnitType_Output, kAudioUnitSubType_HALOutput, kAudioUnitManufacturer_Apple, 0, 0 }; AudioUnit u; AudioComponentInstanceNew (AudioComponentFindNext (nullptr, &d), &u);
                e1 = AudioUnitSetProperty (u, kAudioOutputUnitProperty_CurrentDevice, kAudioUnitScope_Global, 0, &dev, sizeof dev); AURenderCallbackStruct c { render, nullptr }; AudioUnitSetProperty (u, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &c, sizeof c);
                e2 = AudioUnitInitialize (u); e3 = AudioOutputUnitStart (u);
            }
            else
            {
                AudioObjectID used = dev;
                if (kind == "aggregate")
                {
                    CFStringRef uid = nullptr; UInt32 s = sizeof uid; auto b = at (kAudioDevicePropertyDeviceUID); AudioObjectGetPropertyData (dev, &b, 0, nullptr, &s, &uid);
                    NSDictionary* g = @{ @"name": @"SSO-25 output", @"uid": [@"sso25-" stringByAppendingString: [[NSUUID UUID] UUIDString]], @"private": @1, @"subdevices": @[ @{ @"uid": (__bridge NSString*) uid, @"channels-in": @0 } ] };
                    e2 = AudioHardwareCreateAggregateDevice ((__bridge CFDictionaryRef) g, &used); usleep (300000);
                    auto c = at (kAudioDevicePropertyStreams, kAudioObjectPropertyScopeInput); s = 0; AudioObjectGetPropertyDataSize (used, &c, 0, nullptr, &s); fprintf (log, "aggregate %d has %u input streams; ", (int) e2, (UInt32) (s / sizeof (AudioStreamID)));
                }
                AudioDeviceIOProcID id = nullptr; e1 = AudioDeviceCreateIOProcID (used, proc, nullptr, &id);
                fprintf (log, "created %d after %.1f s; ", (int) e1, CFAbsoluteTimeGetCurrent() - t0); fflush (log);
                if (kind == "usage" && inStreams > 0)
                {
                    std::vector<char> m (offsetof (AudioHardwareIOProcStreamUsage, mStreamIsOn) + inStreams * sizeof (UInt32)); auto* u = (AudioHardwareIOProcStreamUsage*) m.data(); u->mIOProc = (void*) id; u->mNumberStreams = inStreams;
                    auto b = at (kAudioDevicePropertyIOProcStreamUsage, kAudioObjectPropertyScopeInput); e2 = AudioObjectSetPropertyData (used, &b, 0, nullptr, (UInt32) m.size(), u);
                }
                e3 = AudioDeviceStart (used, id);
            }
            fprintf (log, "started %d %d %d after %.1f s; ", (int) e1, (int) e2, (int) e3, CFAbsoluteTimeGetCurrent() - t0); fflush (log);
        });
        dispatch_after (dispatch_time (DISPATCH_TIME_NOW, 7 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ fprintf (log, "%d blocks in 7 s, inputs %d\n", calls.load(), inputs.load()); fclose (log); });
        dispatch_after (dispatch_time (DISPATCH_TIME_NOW, 9 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{ _exit (0); });
        [NSApp run];
    }
}
