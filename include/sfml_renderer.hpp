#pragma once

#include <SFML/Graphics.hpp>
#include <cstddef>
#include <exception>
#include <print>
#include <stdexec/execution.hpp>
#include <type_traits>
#include <utility>

#include "types.hpp"

class SFMLRender {
public:
    template <typename Receiver>
    struct OperationState {
        Receiver receiver_;
        RenderResult render_result_;
        sf::Image &image_;
        sf::Texture &texture_;
        sf::Sprite &sprite_;
        sf::RenderWindow &window_;
        RenderSettings render_settings_;

        friend void tag_invoke(stdexec::start_t, OperationState &self) noexcept {
            try {
                if (!self.render_result_.color_data.empty()) {
                    std::size_t h =
                        std::min<std::size_t>(self.render_result_.color_data.size(), self.render_settings_.height);

                    for (std::size_t y = 0; y < h; ++y) {
                        auto &row = self.render_result_.color_data[y];
                        std::size_t w = std::min<std::size_t>(row.size(), self.render_settings_.width);
                        for (std::size_t x = 0; x < w; ++x) {
                            const auto &c = row[x];
                            self.image_.setPixel(static_cast<unsigned>(x), static_cast<unsigned>(y),
                                                 sf::Color(c.r, c.g, c.b));
                        }
                    }

                    self.texture_.update(self.image_);
                    self.sprite_.setTexture(self.texture_, true);
                    self.window_.clear();
                    self.window_.draw(self.sprite_);
                    self.window_.display();
                }

                stdexec::set_value(std::move(self.receiver_));
            } catch (...) {
                stdexec::set_error(std::move(self.receiver_), std::current_exception());
            }
        }
    };

    RenderResult render_result_;
    sf::Image &image_;
    sf::Texture &texture_;
    sf::Sprite &sprite_;
    sf::RenderWindow &window_;
    RenderSettings render_settings_;

    SFMLRender(RenderResult render_result, sf::Image &image, sf::Texture &texture, sf::Sprite &sprite,
               sf::RenderWindow &window, RenderSettings render_settings)
        : render_result_(std::move(render_result)), image_{image}, texture_{texture}, sprite_{sprite}, window_{window},
          render_settings_{render_settings} {}

    template <class Env>
    friend auto tag_invoke(stdexec::get_completion_signatures_t, const SFMLRender &, Env) noexcept {
        return stdexec::completion_signatures<stdexec::set_value_t(), stdexec::set_error_t(std::exception_ptr),
                                              stdexec::set_stopped_t()>{};
    }

    template <typename Receiver>
    friend auto tag_invoke(stdexec::connect_t, SFMLRender &&self, Receiver &&receiver) {
        using Rec = std::decay_t<Receiver>;
        using Op = OperationState<Rec>;
        return Op{
            std::forward<Receiver>(receiver),
            std::move(self.render_result_),
            self.image_,
            self.texture_,
            self.sprite_,
            self.window_,
            self.render_settings_,
        };
    }
};

namespace stdexec {
template <>
inline constexpr bool enable_sender<SFMLRender> = true;
}
