// iOS side of MobileMedia.h: Now Playing on the lock screen, remote commands
// from the lock screen and earbuds, headphone-pull detection, and brightness.
// Compiled only for iOS (see CMakeLists.txt).

#include "MobileMedia.h"
#include <juce_events/juce_events.h>

#import <MediaPlayer/MediaPlayer.h>
#import <AVFoundation/AVFoundation.h>
#import <UIKit/UIKit.h>

namespace
{
    mobilemedia::Callbacks callbacks;
    id routeObserver = nil;
    juce::String lastTitle, lastSubtitle;
    bool lastPlaying = false, inited = false;
    float savedBrightness = -1.0f;

    void onMessageThread (std::function<void()> fn)
    {
        juce::MessageManager::callAsync (std::move (fn));
    }
}

namespace mobilemedia
{

void init (const Callbacks& cb)
{
    if (inited) return;
    inited = true;
    callbacks = cb;

    auto* centre = [MPRemoteCommandCenter sharedCommandCenter];
    [centre.playCommand addTargetWithHandler: ^MPRemoteCommandHandlerStatus (MPRemoteCommandEvent*)
    {
        onMessageThread ([] { if (callbacks.onPlay) callbacks.onPlay(); });
        return MPRemoteCommandHandlerStatusSuccess;
    }];
    [centre.pauseCommand addTargetWithHandler: ^MPRemoteCommandHandlerStatus (MPRemoteCommandEvent*)
    {
        onMessageThread ([] { if (callbacks.onStop) callbacks.onStop(); });
        return MPRemoteCommandHandlerStatusSuccess;
    }];
    [centre.stopCommand addTargetWithHandler: ^MPRemoteCommandHandlerStatus (MPRemoteCommandEvent*)
    {
        onMessageThread ([] { if (callbacks.onStop) callbacks.onStop(); });
        return MPRemoteCommandHandlerStatusSuccess;
    }];
    [centre.togglePlayPauseCommand addTargetWithHandler: ^MPRemoteCommandHandlerStatus (MPRemoteCommandEvent*)
    {
        onMessageThread ([]
        {
            if (lastPlaying) { if (callbacks.onStop) callbacks.onStop(); }
            else             { if (callbacks.onPlay) callbacks.onPlay(); }
        });
        return MPRemoteCommandHandlerStatusSuccess;
    }];
    centre.nextTrackCommand.enabled = NO;
    centre.previousTrackCommand.enabled = NO;

    // Headphones pulled: the system reports the old route as unavailable.
    routeObserver = [[NSNotificationCenter defaultCenter]
        addObserverForName: AVAudioSessionRouteChangeNotification
                    object: nil
                     queue: nil
                usingBlock: ^(NSNotification* note)
    {
        const auto reason = [note.userInfo[AVAudioSessionRouteChangeReasonKey] unsignedIntegerValue];
        if (reason == AVAudioSessionRouteChangeReasonOldDeviceUnavailable)
            onMessageThread ([] { if (callbacks.onHeadphonesPulled) callbacks.onHeadphonesPulled(); });
    }];
}

void shutdown()
{
    if (! inited) return;
    if (routeObserver != nil)
    {
        [[NSNotificationCenter defaultCenter] removeObserver: routeObserver];
        routeObserver = nil;
    }
    [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = nil;
    setScreenBrightness (-1.0f);
    inited = false;
}

void setNowPlaying (const juce::String& title, const juce::String& subtitle, bool playing)
{
    if (title == lastTitle && subtitle == lastSubtitle && playing == lastPlaying) return;
    lastTitle = title; lastSubtitle = subtitle; lastPlaying = playing;

    // juce::String -> NSString via the public UTF-8 accessor; the JUCE
    // juceStringToNS helper is internal to the framework and not visible here.
    auto toNS = [] (const juce::String& s) { return [NSString stringWithUTF8String: s.toRawUTF8()]; };
    auto* info = [NSMutableDictionary dictionary];
    info[MPMediaItemPropertyTitle]  = toNS (title.isEmpty() ? juce::String ("Nebula Tide") : title);
    info[MPMediaItemPropertyArtist] = toNS (subtitle);
    info[MPNowPlayingInfoPropertyIsLiveStream] = @YES;
    info[MPNowPlayingInfoPropertyPlaybackRate] = playing ? @1.0 : @0.0;
    [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = info;
    if (@available (iOS 13.0, *))
        [MPNowPlayingInfoCenter defaultCenter].playbackState = playing ? MPNowPlayingPlaybackStatePlaying
                                                                       : MPNowPlayingPlaybackStatePaused;
}

void setScreenBrightness (float level)
{
    auto* screen = [UIScreen mainScreen];
    if (level < 0.0f)
    {
        if (savedBrightness >= 0.0f) { screen.brightness = savedBrightness; savedBrightness = -1.0f; }
        return;
    }
    if (savedBrightness < 0.0f) savedBrightness = (float) screen.brightness;
    screen.brightness = juce::jlimit (0.0f, 1.0f, level);
}

} // namespace mobilemedia
