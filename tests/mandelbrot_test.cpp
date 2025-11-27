#include <gtest/gtest.h>
#include <stdexec/execution.hpp>

#include <cstddef>
#include <exception>
#include <future>
#include <memory>
#include <optional>
#include <tuple>

#include "mandelbrot.hpp"
#include "mandelbrot_fractal_utils.hpp"
#include "mandelbrot_renderer.hpp"
#include "mandelbrot_sender.hpp"
#include "types.hpp"

TEST(MandelbrotSenderTest, ComputesSinglePixelIterations) {
    mandelbrot::ViewPort viewport{};
    RenderSettings settings;
    settings.width = 8;
    settings.height = 6;
    settings.max_iterations = 64;
    settings.escape_radius = 2.0;

    PixelRegion region{};
    region.start_row = 2;
    region.end_row = 3;
    region.start_col = 4;
    region.end_col = 5;

    auto sender = MakeMandelbrotSender(viewport, settings, region);

    auto opt_matrix = stdexec::sync_wait(std::move(sender));
    ASSERT_TRUE(opt_matrix.has_value());

    const auto &tup = *opt_matrix;
    const PixelMatrix &matrix = std::get<0>(tup);

    ASSERT_EQ(matrix.size(), 1u);
    ASSERT_EQ(matrix[0].size(), 1u);

    const std::uint32_t x = region.start_col;
    const std::uint32_t y = region.start_row;

    auto c = mandelbrot::Pixel2DToComplex(x, y, viewport, settings.width, settings.height);

    auto expected = mandelbrot::CalculateIterationsForPoint(c, settings.max_iterations, settings.escape_radius);

    EXPECT_EQ(matrix[0][0], expected);
}

TEST(MandelbrotRendererTest, ProducesFullImage) {
    mandelbrot::ViewPort viewport{};
    RenderSettings settings;
    settings.width = 16;
    settings.height = 12;
    settings.max_iterations = 32;
    settings.escape_radius = 2.0;

    MandelbrotRenderer renderer{4};

    auto sender = renderer.RenderAsync<4>(viewport, settings);
    auto opt_result = stdexec::sync_wait(std::move(sender));
    ASSERT_TRUE(opt_result.has_value());

    const auto &tup = *opt_result;
    const RenderResult &result = std::get<0>(tup);

    EXPECT_EQ(result.pixel_data.size(), settings.height);
    EXPECT_EQ(result.color_data.size(), settings.height);

    for (std::size_t y = 0; y < result.pixel_data.size(); ++y) {
        EXPECT_EQ(result.pixel_data[y].size(), settings.width);
        EXPECT_EQ(result.color_data[y].size(), settings.width);
    }

    auto cx = settings.width / 2;
    auto cy = settings.height / 2;
    auto iterations = result.pixel_data[cy][cx];
    auto color = result.color_data[cy][cx];

    EXPECT_LE(iterations, settings.max_iterations);
    if (iterations == settings.max_iterations) {
        auto black = mandelbrot::RgbColors::BLACK;
        EXPECT_EQ(color.r, black.r);
        EXPECT_EQ(color.g, black.g);
        EXPECT_EQ(color.b, black.b);
    }
}

struct PipelineProbe {
    struct SharedState {
        std::promise<RenderResult> promise;
        bool stopped{false};
        bool has_error{false};
    };

    std::shared_ptr<SharedState> shared;

    friend void tag_invoke(stdexec::set_value_t, PipelineProbe &&self, RenderResult result) noexcept {
        self.shared->promise.set_value(std::move(result));
    }

    friend void tag_invoke(stdexec::set_error_t, PipelineProbe &&self, std::exception_ptr e) noexcept {
        self.shared->has_error = true;
        try {
            self.shared->promise.set_exception(e);
        } catch (...) {
        }
    }

    friend void tag_invoke(stdexec::set_stopped_t, PipelineProbe &&self) noexcept { self.shared->stopped = true; }
};

namespace stdexec {
template <>
inline constexpr bool enable_receiver<PipelineProbe> = true;
}

TEST(PipelineReceiverTest, ReceivesRenderResult) {
    mandelbrot::ViewPort viewport{};
    RenderSettings settings;
    settings.width = 10;
    settings.height = 8;
    settings.max_iterations = 20;
    settings.escape_radius = 2.0;

    MandelbrotRenderer renderer{2};
    AppState state;
    state.viewport = viewport;

    CalculateMandelbrotAsyncSender sender{state, settings, renderer};

    auto shared = std::make_shared<PipelineProbe::SharedState>();
    PipelineProbe recv{shared};

    auto op = stdexec::connect(std::move(sender), recv);
    auto fut = shared->promise.get_future();

    stdexec::start(op);

    RenderResult result = fut.get();

    EXPECT_FALSE(shared->has_error);
    EXPECT_FALSE(shared->stopped);

    EXPECT_EQ(result.pixel_data.size(), settings.height);
    EXPECT_EQ(result.color_data.size(), settings.height);
}

TEST(IntegrationTest, CalculateMandelbrotAsyncSenderSyncWait) {
    mandelbrot::ViewPort viewport{};
    RenderSettings settings;
    settings.width = 20;
    settings.height = 15;
    settings.max_iterations = 40;
    settings.escape_radius = 2.0;

    MandelbrotRenderer renderer{4};
    AppState state;
    state.viewport = viewport;

    CalculateMandelbrotAsyncSender sender{state, settings, renderer};

    auto opt_result = stdexec::sync_wait(std::move(sender));
    ASSERT_TRUE(opt_result.has_value());

    const auto &tup = *opt_result;
    const RenderResult &result = std::get<0>(tup);

    EXPECT_EQ(result.pixel_data.size(), settings.height);
    EXPECT_EQ(result.color_data.size(), settings.height);
}
