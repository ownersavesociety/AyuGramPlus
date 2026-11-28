/*
This file is part of Telegram Desktop,
the official desktop application for the Telegram messaging service.

For license and copyright information please follow this link:
https://github.com/telegramdesktop/tdesktop/blob/master/LEGAL
*/
#pragma once

#include <QtGui/QColor>
#include <optional>

namespace Ui {

void SetAppliedBubbleRadius(int value);
void SetBubbleRadiusOverride(int value);
void ClearBubbleRadiusOverride();
void SetSyncMediaThumbRadiusWithBubble(bool enabled);
void SetCustomBubbleLinkColorOverride(std::optional<QColor> color);
[[nodiscard]] std::optional<QColor> CustomBubbleLinkColorOverride();

[[nodiscard]] int BubbleRadiusSmall();
[[nodiscard]] int BubbleRadiusLarge();

[[nodiscard]] int MsgFileThumbRadiusSmall();
[[nodiscard]] int MsgFileThumbRadiusLarge();

extern const char kOptionUseSmallMsgBubbleRadius[];

} // namespace Ui
