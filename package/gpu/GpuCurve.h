// SPDX-License-Identifier: BSD-2-Clause-Patent
// When the graphics change their speed: decisions only, no hardware (Gpu.cpp does the work; tests/gpucurve.cpp tries it on a computer).
//
// Rather too fast than too slow. Up: straight to the top, at the first sign of a finger or of a job, because Gpu.cpp is woken by the event itself and
// does not look every so often. Down: only when nothing runs, in small steps, after a calm time that doubles whenever it turns out to have been too
// short. The ways up and down are far apart, so that it cannot swing: up from 2.5 ms of work in a refresh, down only when 2 ms are left at the new speed.
#pragma once
#include <stdint.h>

namespace gpu_curve {
constexpr uint32_t kRows = 13, kTop = kRows - 1, kMoving = 5, kLowest = 2;     // kMoving: never below while pictures come. Row 1 belongs to the sleep code.
constexpr uint32_t kMhz[kRows] = {0, 231, 310, 366, 422, 500, 578, 629, 680, 720, 770, 834, 903};
enum Mode : uint32_t { kOff, kMeasure, kGentle, kSaving };      // kMeasure changes nothing; kGentle rests only when nothing happens; kSaving also slows down for steady light pictures
enum Why : uint32_t { kNothing, kInput, kJob, kLoad, kFull, kHeat, kCalm, kLight, kWhys };

constexpr uint64_t kInputUs = 700000, kAfterInputUs = 3000000;  // a list runs on after the finger has left
constexpr uint64_t kCalmUs = 250000, kCalmMostUs = 4000000, kStepUs = 16000, kSwingUs = 1000000;
constexpr uint64_t kFrameUs = 8333, kLoadUs = 2500, kLeftUs = 2000, kLookUs = 16667, kSteadyUs = 500000, kPicturesUs = 250000;
constexpr uint32_t kJobsPerPicture = 6;

struct Look {
    uint64_t us, input, job;                                    // now, the last sign of a finger, the last job handed over; 0: none yet
    uint64_t busy;                                              // how long the graphics worked so far; may start again from 0
    uint32_t jobs, pictures;                                    // counted
    uint32_t row, cap, low;                                     // the step now; the highest allowed (heat, adaptive clock); the lowest for rest
    bool running, lit, full;
};
struct Answer {
    uint32_t row;
    uint64_t us;                                                // look again after this; 0: not before a finger or a job
    Why why;
};

class Policy {
    uint64_t work_ = 0, calm_ = kCalmUs, steady_ = kSteadyUs, stepped_ = 0, upped_ = 0, rested_ = 0, picture_ = 0;
    uint64_t busy_ = 0, window_ = 0, inWindow_ = 0, since_ = 0, looked_ = 0, most_ = 0;
    uint32_t jobs_ = 0, pictures_ = 0, jobsHere_ = 0, picturesHere_ = 0;
    bool started_ = false, resting_ = false;

    void begin(uint64_t us)                                     // a new stretch of steady work is looked at
    {
        since_ = us, most_ = 0, jobsHere_ = picturesHere_ = 0;
    }
    void faster(const Look &in)
    {
        if ((stepped_ && in.us - stepped_ < kSwingUs) || (upped_ && in.us - upped_ < 2 * kSwingUs)) {   // it was too early: wait longer the next time
            uint64_t &wait = resting_ ? calm_ : steady_;
            wait = wait * 2 > kCalmMostUs ? kCalmMostUs : wait * 2;
        } else if (rested_ && in.us - rested_ >= kCalmMostUs) {
            calm_ = kCalmUs, steady_ = kSteadyUs;
        }
        begin(in.us);
        upped_ = in.us;
        resting_ = false;
    }
    Answer up(const Look &in, uint32_t top, Why why)
    {
        if (in.row < top) faster(in);
        resting_ = false;
        rested_ = 0;
        return {top, 0, why};
    }

public:
    void reset() { *this = Policy(); }
    static uint32_t under(uint32_t row, uint32_t low)           // the next step on the way to rest
    {
        const uint32_t next = row > 9 ? 9 : row > 7 ? 7 : row > 5 ? 5 : row > 3 ? 3 : 2;
        return next < low ? low : next;
    }
    uint64_t calm() const { return calm_; }

    Answer next(const Look &in, uint32_t mode)
    {
        const uint32_t top = in.cap < kTop ? in.cap : kTop;
        if (!started_) {
            started_ = true;
            jobs_ = in.jobs, pictures_ = in.pictures, busy_ = in.busy, looked_ = window_ = work_ = in.us;
            begin(in.us);
        }
        const uint32_t jobs = in.jobs - jobs_, pictures = in.pictures - pictures_;
        const uint64_t busy = in.busy >= busy_ ? in.busy - busy_ : 0, passed = in.us - looked_;
        jobs_ = in.jobs, pictures_ = in.pictures, busy_ = in.busy, looked_ = in.us;
        jobsHere_ += jobs, picturesHere_ += pictures;
        if (in.running) work_ = in.us;
        else if (jobs) work_ = in.job && in.job <= in.us && in.job > work_ ? in.job : in.us;
        if (pictures) picture_ = in.us;
        // What it worked in one refresh, from the first job on.
        const bool fresh = in.us - window_ >= kFrameUs;
        inWindow_ = fresh ? busy : inWindow_ + busy;
        if (fresh) window_ = in.us - (passed < kFrameUs ? passed : 0);
        if (passed <= 2 * kLookUs && inWindow_ > most_) most_ = inWindow_;

        if (mode < kGentle) return {top, 0, kNothing};
        if (in.row > top) return {top, 1000, kHeat};
        if (in.full) {
            work_ = in.us;                                      // the calm time begins when it ends
            Answer a = up(in, top, kFull);
            a.us = kCalmUs;
            return a;
        }
        const uint64_t finger = in.input && in.input <= in.us ? in.us - in.input : in.input ? 0 : UINT64_MAX;
        if (finger < kInputUs) {
            Answer a = up(in, top, kInput);
            a.us = kInputUs - finger;
            return a;
        }
        const uint64_t quiet = in.us - work_;
        const bool working = in.running || jobs;
        const uint32_t low = !in.lit ? kLowest : in.low < kLowest ? kLowest : in.low > top ? top : in.low;
        const bool light = mode == kSaving && finger >= kAfterInputUs;       // nobody waits for these pictures
        if (in.row < top) {
            if (working && !light) {
                Answer a = up(in, top, kJob);
                a.us = calm_;
                return a;
            }
            if (light && inWindow_ >= kLoadUs) {
                Answer a = up(in, top, kLoad);
                a.us = kLookUs;
                return a;
            }
            if (light && jobsHere_ > (picturesHere_ + 1) * kJobsPerPicture) {   // not pictures: somebody computes and waits
                Answer a = up(in, top, kJob);
                a.us = calm_;
                return a;
            }
            if (working && in.row < kMoving && in.row < top) {
                faster(in);
                return {kMoving < top ? kMoving : top, 1000, kJob};
            }
            // A light job at a low step: look again when it should long have ended.
            if (working && in.row == kMoving) return {in.row, in.running && inWindow_ + 200 < kLoadUs ? kLoadUs - inWindow_ : 1000, kNothing};
        }
        if (quiet < calm_ && !(resting_ && !working)) {
            if (!light) return {in.row, calm_ - quiet, kNothing};
            // Steady light pictures: one step at a time, and only when the busiest refresh leaves much room at the new speed.
            const bool pictured = picture_ && in.us - picture_ < kPicturesUs && picturesHere_ && jobsHere_ <= picturesHere_ * kJobsPerPicture;
            const uint32_t slower = in.row - 1;
            if (in.us - since_ >= steady_) {
                const bool room = pictured && in.row > kMoving && most_ * kMhz[in.row] / kMhz[slower] <= kLeftUs;
                if (room && in.running) return {in.row, 1000, kNothing};     // between two pictures only
                begin(in.us);
                if (room) {
                    stepped_ = in.us;
                    resting_ = false;
                    return {slower, kLookUs, kLight};
                }
            }
            return {in.row, in.row <= kMoving && !in.running ? calm_ - quiet : kLookUs, kNothing};
        }
        if (in.row <= low) {
            resting_ = true;
            if (!rested_) rested_ = in.us;
            return in.row < low ? Answer{low, kStepUs, kCalm} : Answer{in.row, 0, kNothing};       // below: as a sleep left it
        }
        if (in.running) return {in.row, 1000, kNothing};
        if (resting_ && in.us - stepped_ < kStepUs) return {in.row, kStepUs - (in.us - stepped_), kNothing};
        resting_ = true;
        if (!rested_) rested_ = in.us;
        stepped_ = in.us;
        const uint32_t next = under(in.row, low);
        return {next, next > low ? kStepUs : 0, kCalm};
    }
};
}   // namespace gpu_curve
