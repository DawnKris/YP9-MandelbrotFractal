#pragma once

#include <exception>
#include <stdexec/execution.hpp>
#include <type_traits>
#include <utility>
#include <vector>

#include "types.hpp"

class MandelbrotSender {
public:
    using is_sender = void;

    template <typename Receiver>
    struct OperationState {
        Receiver receiver_;
        mandelbrot::ViewPort viewport_;
        RenderSettings settings_;
        PixelRegion region_;

        friend void tag_invoke(stdexec::start_t, OperationState &self) noexcept {
            try {
                const std::uint32_t region_height = self.region_.end_row - self.region_.start_row;
                const std::uint32_t region_width = self.region_.end_col - self.region_.start_col;

                PixelMatrix result(region_height, std::vector<std::uint32_t>(region_width));

                for (std::uint32_t dy = 0; dy < region_height; ++dy) {
                    const std::uint32_t y = self.region_.start_row + dy;
                    for (std::uint32_t dx = 0; dx < region_width; ++dx) {
                        const std::uint32_t x = self.region_.start_col + dx;

                        auto c = mandelbrot::Pixel2DToComplex(x, y, self.viewport_, self.settings_.width,
                                                              self.settings_.height);

                        auto iterations = mandelbrot::CalculateIterationsForPoint(c, self.settings_.max_iterations,
                                                                                  self.settings_.escape_radius);

                        result[dy][dx] = iterations;
                    }
                }

                stdexec::set_value(std::move(self.receiver_), std::move(result));
            } catch (...) {
                stdexec::set_error(std::move(self.receiver_), std::current_exception());
            }
        }
    };

    mandelbrot::ViewPort viewport_;
    RenderSettings settings_;
    PixelRegion region_;

    MandelbrotSender(mandelbrot::ViewPort viewport, RenderSettings settings, PixelRegion region)
        : viewport_{viewport}, settings_{settings}, region_{region} {}

    template <class Env>
    friend auto tag_invoke(stdexec::get_completion_signatures_t, MandelbrotSender, Env) noexcept {
        return stdexec::completion_signatures<stdexec::set_value_t(PixelMatrix),
                                              stdexec::set_error_t(std::exception_ptr), stdexec::set_stopped_t()>{};
    }

    template <typename Receiver>
    friend auto tag_invoke(stdexec::connect_t, MandelbrotSender self, Receiver &&receiver) {
        using Rec = std::decay_t<Receiver>;
        using Op = OperationState<Rec>;
        return Op{
            std::forward<Receiver>(receiver),
            self.viewport_,
            self.settings_,
            self.region_,
        };
    }
};

[[nodiscard]] inline auto MakeMandelbrotSender(mandelbrot::ViewPort viewport, RenderSettings settings,
                                               PixelRegion region) {
    return MandelbrotSender{viewport, settings, region};
}
