#pragma once

#include <chrono>
#include <exception>
#include <optional>
#include <tuple>

#include <stdexec/execution.hpp>

#include "mandelbrot_renderer.hpp"

class CalculateMandelbrotAsyncSender {
public:
    explicit CalculateMandelbrotAsyncSender(AppState &state, RenderSettings render_settings,
                                            MandelbrotRenderer &renderer)
        : render_settings_{render_settings}, renderer_{renderer}, state_{state} {}

    template <class Env>
    friend auto tag_invoke(stdexec::get_completion_signatures_t, const CalculateMandelbrotAsyncSender &, Env) noexcept {
        return stdexec::completion_signatures<stdexec::set_value_t(RenderResult),
                                              stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>{};
    }

    template <typename Receiver>
    struct OperationState {
        Receiver receiver_;
        RenderSettings render_settings_;
        MandelbrotRenderer &renderer_;
        AppState &state_;

        friend void tag_invoke(stdexec::start_t, OperationState &self) noexcept {
            using stdexec::set_error;
            using stdexec::set_stopped;
            using stdexec::set_value;

            try {
                RenderResult result{};

                if (!self.state_.need_rerender) {
                    result.viewport = self.state_.viewport;
                    result.settings = self.render_settings_;
                    set_value(std::move(self.receiver_), std::move(result));
                    return;
                }

                self.state_.need_rerender = false;

                auto start = std::chrono::steady_clock::now();

                auto sender = self.renderer_.RenderAsync<THREAD_POOL_SIZE>(self.state_.viewport, self.render_settings_);

                auto opt = stdexec::sync_wait(std::move(sender));
                if (!opt.has_value()) {
                    set_stopped(std::move(self.receiver_));
                    return;
                }

                const auto &tup = *opt;
                result = std::get<0>(tup);

                auto now = std::chrono::steady_clock::now();
                result.render_time = std::chrono::duration_cast<std::chrono::milliseconds>(now - start);

                set_value(std::move(self.receiver_), std::move(result));
            } catch (...) {
                set_error(std::move(self.receiver_), std::current_exception());
            }
        }
    };

    template <typename Receiver>
    friend auto tag_invoke(stdexec::connect_t, CalculateMandelbrotAsyncSender &&self, Receiver &&receiver) {
        using Rec = std::decay_t<Receiver>;
        using Op = OperationState<Rec>;
        return Op{
            std::forward<Receiver>(receiver),
            self.render_settings_,
            self.renderer_,
            self.state_,
        };
    }

private:
    RenderSettings render_settings_;
    MandelbrotRenderer &renderer_;
    AppState &state_;
};

namespace stdexec {
template <>
inline constexpr bool enable_sender<CalculateMandelbrotAsyncSender> = true;
}
