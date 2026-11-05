#pragma once
#include <juce_gui_extra/juce_gui_extra.h>

// ── Local notifications ───────────────────────────────────────────────────
//
// Two uses: the bedtime reminder and the wake-up. Both are one-shot and get
// re-armed whenever the app runs, because the platforms' repeating timers
// count from "now", not from a clock time. Desktop builds compile to nothing.

namespace reminders
{
   #if JUCE_PUSH_NOTIFICATIONS && (JUCE_IOS || JUCE_ANDROID)
    inline void setup()
    {
        auto* pn = juce::PushNotifications::getInstance();
       #if JUCE_ANDROID
        juce::PushNotifications::ChannelGroup group;
        group.identifier = "nebula"; group.name = "Nebula Tide";
        juce::PushNotifications::Channel ch;
        ch.identifier = "night"; ch.name = "Bedtime and wake-up";
        ch.importance = juce::PushNotifications::Channel::high;
        ch.groupId = "nebula";
        ch.description = "Bedtime reminders and the morning wake-up.";
        pn->setupChannels ({ group }, { ch });
       #else
        juce::PushNotifications::Settings s;
        s.allowAlert = true; s.allowSound = true; s.allowBadge = false;
        pn->requestPermissionsWithSettings (s);
       #endif
    }

    inline void schedule (const juce::String& id, const juce::String& title, const juce::String& body, double secondsFromNow)
    {
        if (secondsFromNow <= 1.0) return;
        juce::PushNotifications::Notification n;
        n.identifier = id;
        n.title = title;
        n.body = body;
        n.triggerIntervalSec = secondsFromNow;
        n.channelId = "night";
        n.icon = "icon";
        n.lockScreenAppearance = juce::PushNotifications::Notification::showCompletely;
        juce::PushNotifications::getInstance()->removePendingLocalNotification (id);
        juce::PushNotifications::getInstance()->sendLocalNotification (n);
    }

    inline void cancel (const juce::String& id)
    {
        juce::PushNotifications::getInstance()->removePendingLocalNotification (id);
    }
   #else
    inline void setup() {}
    inline void schedule (const juce::String&, const juce::String&, const juce::String&, double) {}
    inline void cancel (const juce::String&) {}
   #endif

    // Seconds from now until the next occurrence of a time of day.
    inline double secondsUntil (int minutesAfterMidnight)
    {
        const auto now = juce::Time::getCurrentTime();
        const int nowMin = now.getHours() * 60 + now.getMinutes();
        int delta = (minutesAfterMidnight - nowMin) * 60 - now.getSeconds();
        if (delta <= 0) delta += 24 * 3600;
        return (double) delta;
    }

    inline juce::String clockText (int minutesAfterMidnight)
    {
        return juce::String (minutesAfterMidnight / 60) + ":" + juce::String (minutesAfterMidnight % 60).paddedLeft ('0', 2);
    }
}
