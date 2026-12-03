// SPDX-License-Identifier: LicenseRef-FNCL-1.1
// Copyright (c) 2026 andre68723

/** @file
 * @brief Bounded initial reads over the routing worker's existing address index.
 */
#pragma once
#include "knx_config.h"
#include <optional>

/** @brief One worker-owned cursor, with no per-address queue, timers or allocations. */
class KnxInitialReads
{
  public:
    /** @brief Start a new connection. Keep the last attempt time to rate-limit rapid reconnects. */
    void start(const KnxInitialSync &policy)
    {
        passes_ = policy.enabled ? 1 + policy.retries : 0;
        cursor_ = 0;
        attempted_ = false;
    }

    bool pending() const
    {
        return passes_ != 0;
    }

    /** @brief Measure the interval from return of the transport call, even for a slow or failed send. */
    void sent_at(int64_t now_us)
    {
        last_us_ = now_us;
    }

    /** @brief Reserve at most one GroupValueRead. Even a failed send consumes this attempt.
     * @pre The caller holds the registry lock and has checked the current connection and command queue.
     */
    std::optional<knx_address_t> next(const KnxInitialSync &policy, const std::vector<KnxCommunicationObject> &objects,
                                      const std::vector<uint16_t> &order, int64_t now_us)
    {
        if (last_us_ >= 0 && now_us - last_us_ < 1000 * policy.interval_ms)
        {
            return {};
        }
        while (passes_)
        {
            while (cursor_ < order.size())
            {
                const auto address = objects[order[cursor_]].parsed_group_address;
                bool needed = false;
                do
                {
                    const auto &o = objects[order[cursor_++]];
                    needed |= o.initial_read && o.readable && !o.live_feedback;
                } while (cursor_ < order.size() && objects[order[cursor_]].parsed_group_address == address);
                if (needed)
                {
                    attempted_ = true;
                    return address;
                }
            }
            if (!attempted_ || passes_ == 1)
            {
                passes_ = 0;
                break;
            }
            // Waiting after the last attempt gives every address at least this response window.
            if (now_us - last_us_ < 1000 * policy.timeout_ms)
            {
                break;
            }
            --passes_;
            cursor_ = 0;
            attempted_ = false;
        }
        return {};
    }

  private:
    int64_t last_us_ = -1;
    uint16_t cursor_ = 0;
    uint8_t passes_ = 0;
    bool attempted_ = false;
};
