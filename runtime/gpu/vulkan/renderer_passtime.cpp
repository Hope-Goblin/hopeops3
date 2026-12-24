// MW2_TIME_PASSES: where the GPU's time goes inside a frame (renderer_state.h).
//
// A timestamp is written at the bottom of the pipe after each rendering
// instance ends and before the next begins: the GPU writes it once everything
// before it is done, so the time between two is the work between them. A
// pass's barrier out waits for the pass, so passes do not overlap much and the
// split is close to what each costs. Uploads and copies between passes go to
// "between passes".
#include "renderer_state.h"
#include "gpu_time.h"
#include "../../log.h"

#include <algorithm>
#include <cstdarg>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#ifdef MW2_HAVE_VULKAN

namespace vk::renderer::detail
{
    namespace
    {
        constexpr uint32_t kMarks = 4096;   // a slot's, a submission at most
        constexpr uint16_t kBetween = 0;

        struct Label
        {
            std::string name;
            uint64_t ticks = 0, instances = 0, draws = 0;
            uint64_t lateZ = 0, lateForAlphaTestOff = 0;
        };

        struct Times
        {
            bool on = false;
            std::chrono::steady_clock::time_point from;
            VkQueryPool pool = VK_NULL_HANDLE;
            double nanosecondsPerTick = 1.0;
            uint64_t mask = ~0ull;
            // What each mark of a slot's submission closes, and the draws
            // made since the mark before.
            std::vector<uint16_t> labels[kFrameSlots];
            std::vector<uint32_t> draws[kFrameSlots];
            uint32_t slot = 0;
            uint64_t drawsAtMark = 0;
            std::vector<Label> table;
            std::map<std::string, uint16_t> byName;
            uint16_t open = kBetween;   // the label of the pass open, kBetween when none
            bool counting = false;
            // MW2_TIME_PASSES_FOR=<seconds>: timed that long and no more out of
            // every MW2_TIME_PASSES_EVERY; in between nothing is marked, and the
            // frames cost what they cost without the timer.
            unsigned stretch = 0;
            bool live = true;
            uint64_t framesAtStart = 0, submissions = 0;
            std::vector<uint64_t> results;
            // MW2_TIME_PASSES_EVERY=<seconds>: the table that often as well,
            // each over the frames since the one before.
            unsigned every = 0;
            std::chrono::steady_clock::time_point printed;
            // MW2_TIME_PASSES_EACH (or MW2_TIME_PASSES_ORDER): a target's
            // passes are told apart by their place among its passes in the
            // frame; how many of each target's this frame has opened so far.
            bool each = false;
            std::map<uint16_t, uint32_t> openedThisFrame;
            // What ended the instance before each one opened, counted, and
            // anything else counted: by the literal that names it, which a
            // draw's count costs one comparison in a small map.
            const char* endedBy = nullptr;
            std::map<const char*, uint64_t> whys;
            // PassTimesDraw: by colour target, how its draws used the depth surface.
            struct DrawStats
            {
                uint64_t draws = 0, usesDepth = 0, attachedUnused = 0, maskZero = 0, maskZeroPoints = 0,
                         maskZeroOpened = 0, opened = 0, passesDepthNeverUsed = 0, passesAttached = 0;
            };
            std::map<std::string, DrawStats> drawStats;
            std::string passKey;
            bool passAttached = false, passUsed = false, passValid = false;
        } t;

        uint16_t LabelFor(const std::string& name)
        {
            const auto [at, added] = t.byName.emplace(name, uint16_t(t.table.size()));
            if (added) t.table.push_back(Label{ name });
            return at->second;
        }

        void Mark(uint16_t label)
        {
            std::vector<uint16_t>& labels = t.labels[t.slot];
            if (labels.size() >= kMarks) return;
            const VkQueryPool pool = t.pool;
            const uint32_t query = t.slot * kMarks + uint32_t(labels.size());
            labels.push_back(label);
            t.draws[t.slot].push_back(uint32_t(g.draws - t.drawsAtMark));
            t.drawsAtMark = g.draws;
            Record([=](VkCommandBuffer command) {
                vkCmdWriteTimestamp(command, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool, query);
            });
        }

        // The slot's last submission is done: its marks are all written.
        void Collect(uint32_t slot)
        {
            std::vector<uint16_t>& labels = t.labels[slot];
            std::vector<uint32_t>& draws = t.draws[slot];
            if (labels.size() > 1 && t.counting)
            {
                t.results.resize(labels.size());
                if (vkGetQueryPoolResults(g.device, t.pool, slot * kMarks, uint32_t(labels.size()),
                                          t.results.size() * sizeof(uint64_t), t.results.data(), sizeof(uint64_t),
                                          VK_QUERY_RESULT_64_BIT) == VK_SUCCESS)
                {
                    for (size_t i = 1; i < labels.size(); i++)
                    {
                        Label& label = t.table[labels[i]];
                        label.ticks += (t.results[i] - t.results[i - 1]) & t.mask;
                        label.draws += draws[i];
                        if (labels[i] != kBetween) label.instances++;
                    }
                    t.submissions++;
                }
            }
            labels.clear();
            draws.clear();
        }

        void PrintPassTimes()
        {
            const uint64_t frames = std::max<uint64_t>(1, g.frames - t.framesAtStart);
            uint64_t all = 0;
            for (const Label& label : t.table) all += label.ticks;
            std::vector<const Label*> order;
            for (const Label& label : t.table) if (label.ticks) order.push_back(&label);
            std::sort(order.begin(), order.end(), [](const Label* a, const Label* b) { return a->ticks > b->ticks; });
            auto ms = [](uint64_t ticks) { return double(ticks) * t.nanosecondsPerTick / 1e6; };
            LOGI("renderer: the GPU's passes over %llu frames (%llu submissions): %.2f ms a frame",
                 (unsigned long long)frames, (unsigned long long)t.submissions, ms(all) / double(frames));
            for (const Label* label : order)
                LOGI("renderer:   %6.2f ms a frame %5.1f%%  %6.1f passes %7.1f draws %6.1f late-Z %6.1f only-alpha-off  %s",
                     ms(label->ticks) / double(frames), 100.0 * double(label->ticks) / double(std::max<uint64_t>(all, 1)),
                     double(label->instances) / double(frames), double(label->draws) / double(frames),
                     double(label->lateZ) / double(frames), double(label->lateForAlphaTestOff) / double(frames),
                     label->name.c_str());
        }
    }

    void StartPassTimes()
    {
        const uint64_t seconds = diag::Number("MW2_TIME_PASSES", UINT64_MAX);
        if (seconds == UINT64_MAX) return;
        uint32_t families = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(g.physical, &families, nullptr);
        std::vector<VkQueueFamilyProperties> properties(families);
        vkGetPhysicalDeviceQueueFamilyProperties(g.physical, &families, properties.data());
        VkPhysicalDeviceProperties device{};
        vkGetPhysicalDeviceProperties(g.physical, &device);
        const uint32_t family = vk::pipeline::QueueFamily();
        const uint32_t bits = family < families ? properties[family].timestampValidBits : 0;
        if (!bits) { LOGW("renderer: MW2_TIME_PASSES: the queue keeps no time"); return; }
        t.mask = bits >= 64 ? ~0ull : (1ull << bits) - 1;
        t.nanosecondsPerTick = vk::gpu_time::NanosecondsPerTick(device.limits);
        VkQueryPoolCreateInfo queries{ VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO };
        queries.queryType = VK_QUERY_TYPE_TIMESTAMP;
        queries.queryCount = kFrameSlots * kMarks;
        if (vkCreateQueryPool(g.device, &queries, nullptr, &t.pool) != VK_SUCCESS) return;
        t.table.push_back(Label{ "between passes: copies, resolves, clears, uploads" });
        t.from = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        t.every = unsigned(diag::Number("MW2_TIME_PASSES_EVERY"));
        t.stretch = unsigned(diag::Number("MW2_TIME_PASSES_FOR"));
        t.live = !t.stretch;
        t.each = diag::Flag("MW2_TIME_PASSES_EACH") || diag::Number("MW2_TIME_PASSES_ORDER") != 0;
        t.on = true;
        LOGI("renderer: timing the GPU's passes from %llu s into the run (MW2_TIME_PASSES)",
             (unsigned long long)seconds);
    }

    void PassTimesBegin(uint32_t slot)
    {
        if (!t.on) return;
        Collect(slot);
        if (t.stretch)
        {
            const auto now = std::chrono::steady_clock::now();
            if (!t.live)
            {
                if (now < t.from) return;
                t.live = true;
                t.counting = false;
                for (Label& label : t.table) label.ticks = label.instances = label.draws = label.lateZ = label.lateForAlphaTestOff = 0;
                t.submissions = 0;
            }
            else if (t.counting && now - t.printed >= std::chrono::seconds(t.stretch))
            {
                PrintPassTimes();
                t.live = t.counting = false;
                t.from = now + std::chrono::seconds(std::max(t.every, t.stretch + 1) - t.stretch);
                t.open = kBetween;
                return;
            }
        }
        if (!t.counting && std::chrono::steady_clock::now() >= t.from)
        {
            t.counting = true;
            t.framesAtStart = g.frames;
            t.printed = std::chrono::steady_clock::now();
        }
        else if (t.counting && t.every && !t.stretch && std::chrono::steady_clock::now() - t.printed >= std::chrono::seconds(t.every))
        {
            PrintPassTimes();
            for (Label& label : t.table) label.ticks = label.instances = label.draws = label.lateZ = label.lateForAlphaTestOff = 0;
            t.framesAtStart = g.frames;
            t.submissions = 0;
            t.printed = std::chrono::steady_clock::now();
        }
        t.slot = slot;
        t.open = kBetween;
        t.openedThisFrame.clear();
        const VkQueryPool pool = t.pool;
        Record([=](VkCommandBuffer command) { vkCmdResetQueryPool(command, pool, slot * kMarks, kMarks); });
        Mark(kBetween);
    }

    void PassTimesOpen(const Target& colour, uint32_t samples)
    {
        if (!t.on || !t.live) return;
        // What came since the last mark, by what ended the instance before:
        // a transfer may be finished only here, after the mark that names it.
        Mark(t.each ? LabelFor(std::string("between passes, up to the next's opening: ") +
                               (t.endedBy ? t.endedBy : "nothing open"))
                    : kBetween);
        if (t.counting) t.whys[t.endedBy ? t.endedBy : "nothing open"]++;
        t.endedBy = nullptr;
        char name[96];
        std::snprintf(name, sizeof name, "%ux%u %ux %s", colour.width * colour.scale, colour.height * colour.scale,
                      samples, gpu::ColorTargetFormatName(colour.guestFormat) ?: "?");
        t.open = LabelFor(name);
        if (t.each)
        {
            // One expensive pass among a target's several (a post effect
            // among the HUD's) is lost in their sum.
            const uint32_t place = ++t.openedThisFrame[t.open];
            std::snprintf(name + std::strlen(name), sizeof name - std::strlen(name), ", its pass %u of the frame", place);
            t.open = LabelFor(name);
        }
    }

    void PassTimesClose()
    {
        if (!t.on || !t.live || t.open == kBetween) return;
        Mark(t.open);
        t.open = kBetween;
    }

    void PassTimesBetween()
    {
        if (t.on && t.live) Mark(kBetween);
    }

    // Counted when the draw is recorded, which is before its frame's times
    // come back; near enough for a table over many frames.
    void PassTimesNoteDraw(bool lateZ, bool lateForAlphaTestOff)
    {
        if (!t.on || !t.counting || t.open == kBetween) return;
        Label& label = t.table[t.open];
        label.lateZ += lateZ;
        label.lateForAlphaTestOff += lateForAlphaTestOff;
    }

    void PassTimesMark(const char* format, ...)
    {
        if (!t.on || !t.live) return;
        char name[96];
        va_list arguments;
        va_start(arguments, format);
        std::vsnprintf(name, sizeof name, format, arguments);
        va_end(arguments);
        Mark(LabelFor(name));
    }

    void PassTimesEndedBy(const char* why)
    {
        if (t.on && !t.endedBy) t.endedBy = why;
    }

    void PassTimesCount(const char* what)
    {
        if (t.on && t.counting) t.whys[what]++;
    }

    void PassTimesDraw(const Target& colour, bool depthAttached, bool usesDepth, bool colourMaskZero, bool points,
                       bool openedInstance)
    {
        if (!t.on || !t.counting) return;
        if (openedInstance && t.passValid && t.passAttached)
        {
            Times::DrawStats& was = t.drawStats[t.passKey];
            was.passesAttached++;
            if (!t.passUsed) was.passesDepthNeverUsed++;
        }
        char name[96];
        std::snprintf(name, sizeof name, "%ux%u %ux %s", colour.width * colour.scale, colour.height * colour.scale,
                      unsigned(colour.samples), gpu::ColorTargetFormatName(colour.guestFormat) ?: "?");
        if (openedInstance)
        {
            t.passKey = name;
            t.passAttached = depthAttached;
            t.passUsed = false;
            t.passValid = true;
        }
        Times::DrawStats& now = t.drawStats[name];
        now.draws++;
        if (openedInstance) now.opened++;
        if (usesDepth) now.usesDepth++;
        if (depthAttached && !usesDepth) now.attachedUnused++;
        if (usesDepth) t.passUsed = true;
        if (colourMaskZero)
        {
            now.maskZero++;
            if (points) now.maskZeroPoints++;
            if (openedInstance) now.maskZeroOpened++;
        }
    }

    // With the device idle.
    void StopPassTimes()
    {
        if (!t.on) return;
        for (uint32_t slot = 0; slot < kFrameSlots; slot++) Collect(slot);
        const uint64_t frames = std::max<uint64_t>(1, g.frames - t.framesAtStart);
        if (t.live) PrintPassTimes();
        for (const auto& [why, count] : t.whys)
            LOGI("renderer:   %6.1f a frame: %s", double(count) / double(frames), why);
        for (const auto& [key, s] : t.drawStats)
            LOGI("renderer:   depth use %s: a frame %.1f draws, %.1f use depth/stencil, %.1f with depth attached unused, "
                 "%.1f colour-mask-0 (%.1f points, %.1f opened an instance), %.1f instances opened, %.1f instances with depth "
                 "attached, %.1f of them never used it", key.c_str(), double(s.draws) / double(frames),
                 double(s.usesDepth) / double(frames), double(s.attachedUnused) / double(frames),
                 double(s.maskZero) / double(frames), double(s.maskZeroPoints) / double(frames),
                 double(s.maskZeroOpened) / double(frames), double(s.opened) / double(frames),
                 double(s.passesAttached) / double(frames), double(s.passesDepthNeverUsed) / double(frames));
        vkDestroyQueryPool(g.device, t.pool, nullptr);
        t.pool = VK_NULL_HANDLE;
        t.on = false;
    }
}

#endif
