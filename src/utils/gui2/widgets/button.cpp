#include "button.hpp"

#include <algorithm>
#include <cmath>

#include "SDL2/SDL2_rotozoom.h"

namespace blunted {

Gui2Button::Gui2Button(Gui2WindowManager* windowManager, const std::string& name, float x_percent,
                       float y_percent, float width_percent, float height_percent,
                       const std::string& caption)
    : Gui2View(windowManager, name, x_percent, y_percent, width_percent, height_percent) {
  isSelectable = true;

  color = windowManager->GetStyle()->GetColor(e_DecorationType_Bright1);

  int x, y, w, h;
  windowManager->GetCoordinates(x_percent, y_percent, width_percent, height_percent, x, y, w, h);
  image = windowManager->CreateImage2D(name, w, h, true);

  captionView =
      new Gui2Caption(windowManager, name + "caption", 1.2, 0.3,
                      std::max(0.1f, width_percent - 2.4f), height_percent - 0.6, caption);
  this->AddView(captionView);
  captionView->Show();

  fadeOutTime_ms = 200;
  fadeOut_ms = fadeOutTime_ms;

  toggleable = false;
  toggled = false;
  active = true;

  Redraw();
}

Gui2Button::~Gui2Button() {}

void Gui2Button::GetImages(std::vector<boost::intrusive_ptr<Image2D>>& target) {
  target.push_back(image);
  Gui2View::GetImages(target);
}

void Gui2Button::Process() {
  // printf("gui2button %s :: processing\n", name.c_str());
  if (fadeOut_ms <= fadeOutTime_ms) {
    fadeOut_ms += windowManager->GetTimeStep_ms();
    if (!IsFocussed() && fadeOut_ms <= fadeOutTime_ms) {  // cool fadeout effect!
      Redraw();
    }
  }

  Gui2View::Process();
}

void Gui2Button::SetColor(const Vector3& color) {
  this->color = color;
  captionView->SetColor(color);
  Redraw();
}

void Gui2Button::Redraw() {
  int x, y, w, h;
  windowManager->GetCoordinates(x_percent, y_percent, width_percent, height_percent, x, y, w, h);

  if (cardStyle) {
    const bool focused = active && IsFocussed();
    const bool activeTab = active && (toggleable && toggled);
    if (!active) {
      image->DrawRectangle(0, 0, w, h, Vector3(225, 232, 228), 200);
      image->DrawRectangle(0, 0, w, 2, Vector3(160, 175, 166), 220);
      captionView->SetColor(Vector3(100, 125, 112));
      captionView->SetOutlineColor(Vector3(225, 232, 228));
    } else if (focused) {
      // ONLY the currently focused card is Vibrant Pink (#E91E63) with Pure White text & drop
      // shadow
      const Vector3 shadowCol(6, 20, 14);
      const Vector3 pinkFill(233, 30, 99);
      const Vector3 whiteRim(255, 255, 255);
      image->DrawRectangle(0, 0, w, h, shadowCol, 180);
      image->DrawRectangle(0, 0, std::max(1, w - 3), std::max(1, h - 3), pinkFill, 255);
      image->DrawRectangle(0, 0, std::max(1, w - 3), 3, whiteRim, 255);
      image->DrawRectangle(0, std::max(0, h - 6), std::max(1, w - 3), 3, whiteRim, 255);
      image->DrawRectangle(0, 0, 3, std::max(1, h - 3), whiteRim, 255);
      image->DrawRectangle(std::max(0, w - 6), 0, 3, std::max(1, h - 3), whiteRim, 255);
      captionView->SetColor(Vector3(255, 255, 255));
      captionView->SetOutlineColor(Vector3(120, 10, 48));
    } else {
      // Unfocused cards: Clean White (#FFFFFF) with Dark Green (#0B4F32) text
      const Vector3 whiteFill(255, 255, 255);
      const Vector3 greenText(11, 79, 50);
      const Vector3 subtleBorder(205, 222, 212);
      image->DrawRectangle(0, 0, w, h, whiteFill, 250);
      image->DrawRectangle(0, 0, w, 2, subtleBorder, 255);
      image->DrawRectangle(0, h - 2, w, 2, subtleBorder, 255);
      image->DrawRectangle(0, 0, 2, h, subtleBorder, 255);
      image->DrawRectangle(w - 2, 0, 2, h, subtleBorder, 255);
      if (activeTab) {
        // Active tab indicator bar in pink without turning the whole card pink
        image->DrawRectangle(0, std::max(0, h - 5), w, 5, Vector3(233, 30, 99), 255);
      }
      captionView->SetColor(greenText);
      captionView->SetOutlineColor(whiteFill);
    }
    image->OnChange();
    return;
  }

  // Base background fill (always slightly transparent dark)
  Vector3 baseColor = windowManager->GetStyle()->GetColor(e_DecorationType_Dark1);
  if (!active) {
    baseColor = windowManager->GetStyle()->GetColor(e_DecorationType_Dark2);
    image->DrawRectangle(0, 0, w, h, baseColor, 120);  // Disabled transparency
  } else {
    // Dynamic full-button highlight overlay (Modern flat style)
    float bias = IsFocussed() ? 0.0f : std::clamp(fadeOut_ms / (float)fadeOutTime_ms, 0.0f, 1.0f);
    Vector3 highlightColor = windowManager->GetStyle()->GetColor(e_DecorationType_Bright2);

    if (toggleable && toggled) {
      highlightColor = windowManager->GetStyle()->GetColor(e_DecorationType_Toggled);
      bias = 0.0f;  // Always highlight if toggled
    }

    // Blend base and highlight based on focus/fade
    Vector3 finalColor = highlightColor * (1.0f - bias) + baseColor * bias;
    int finalAlpha = 200 + int(55.0f * (1.0f - bias));  // Fully opaque on hover

    image->DrawRectangle(0, 0, w, h, finalColor, finalAlpha);

    // Sleek border highlight for extra polish
    if (IsFocussed() || (toggleable && toggled)) {
      image->DrawRectangle(0, 0, w, 2, highlightColor, 255);      // Top border
      image->DrawRectangle(0, h - 2, w, 2, highlightColor, 255);  // Bottom border
    }
  }

  image->OnChange();
}

void Gui2Button::ProcessWindowingEvent(WindowingEvent* event) {
  if (event->IsActivate() && active) {
    windowManager->PlayClickSound();
    if (toggleable) {
      if (toggled) {
        toggled = false;
      } else {
        toggled = true;
      }
      Redraw();
    }
    sig_OnClick(this);
  } else {
    event->Ignore();
  }
}

void Gui2Button::OnGainFocus() {
  windowManager->PlayHoverSound();
  Redraw();
  sig_OnGainFocus(this);
}

void Gui2Button::OnLoseFocus() {
  fadeOut_ms = cardStyle ? fadeOutTime_ms : 0;
  if (cardStyle)
    Redraw();
  sig_OnLoseFocus(this);
}

}  // namespace blunted
