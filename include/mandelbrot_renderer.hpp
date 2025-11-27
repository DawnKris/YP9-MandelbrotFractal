#pragma once

#include <cstddef>
#include <exec/static_thread_pool.hpp>
#include <stdexec/execution.hpp>
#include <utility>

#include "mandelbrot_sender.hpp"
#include "types.hpp"

class MandelbrotRenderer {
private:
    exec::static_thread_pool thread_pool_;

public:
    explicit MandelbrotRenderer(std::uint32_t num_threads = std::thread::hardware_concurrency())
        : thread_pool_{num_threads} {}

    template <size_t N>
    [[nodiscard]] auto RenderAsync(mandelbrot::ViewPort viewport, RenderSettings settings) {
        const std::uint32_t rows_per_task = settings.height / N;

        struct RegionResult {
            PixelRegion region;
            PixelMatrix pixel_data;
            ColorMatrix color_data;
        };

        auto scheduler = thread_pool_.get_scheduler();

        auto make_region_sender = [scheduler, viewport, settings, rows_per_task](auto index) {
            constexpr std::size_t I = decltype(index)::value;

            PixelRegion region{};
            region.start_row = static_cast<std::uint32_t>(I * rows_per_task);
            region.end_row = (I == N - 1) ? settings.height : static_cast<std::uint32_t>((I + 1) * rows_per_task);
            region.start_col = 0;
            region.end_col = settings.width;

            return stdexec::schedule(scheduler) | stdexec::let_value([viewport, settings, region]() {
                       return MakeMandelbrotSender(viewport, settings, region);
                   }) |
                   stdexec::then([settings, region](PixelMatrix pixels) {
                       RegionResult rr;
                       rr.region = region;
                       rr.pixel_data = std::move(pixels);

                       const std::size_t h = rr.pixel_data.size();
                       rr.color_data.resize(h);
                       for (std::size_t y = 0; y < h; ++y) {
                           const std::size_t w = rr.pixel_data[y].size();
                           rr.color_data[y].resize(w);
                           for (std::size_t x = 0; x < w; ++x) {
                               rr.color_data[y][x] =
                                   mandelbrot::IterationsToColor(rr.pixel_data[y][x], settings.max_iterations);
                           }
                       }

                       return rr;
                   });
        };

        auto all_senders = [&]<std::size_t... Is>(std::index_sequence<Is...>) {
            return stdexec::when_all(make_region_sender(std::integral_constant<std::size_t, Is>{})...);
        }(std::make_index_sequence<N>{});

        return all_senders | stdexec::then([viewport, settings](auto... region_results) {
                   RenderResult result;
                   result.viewport = viewport;
                   result.settings = settings;
                   result.pixel_data.assign(settings.height, std::vector<std::uint32_t>(settings.width));
                   result.color_data.assign(settings.height, std::vector<mandelbrot::RgbColor>(settings.width));

                   auto process_region = [&](const auto &rr) {
                       const auto region_height = rr.region.end_row - rr.region.start_row;
                       const auto region_width = rr.region.end_col - rr.region.start_col;

                       for (std::uint32_t dy = 0; dy < region_height; ++dy) {
                           for (std::uint32_t dx = 0; dx < region_width; ++dx) {
                               const std::uint32_t y = rr.region.start_row + dy;
                               const std::uint32_t x = rr.region.start_col + dx;
                               result.pixel_data[y][x] = rr.pixel_data[dy][dx];
                               result.color_data[y][x] = rr.color_data[dy][dx];
                           }
                       }
                   };

                   (process_region(region_results), ...);

                   return result;
               });
    }
};
