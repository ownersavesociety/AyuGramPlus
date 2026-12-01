// This is part of MediaTok (AyuGramPlus fork) — Waves 26-27 Windows Desktop Parity Suite.
#pragma once

#include "api/api_common.h"
#include "base/basic_types.h"
#include "data/data_types.h"
#include "scheme.h"

#include <QtGui/QColor>
#include <QtCore/QString>

#include <memory>
#include <optional>

class History;
class HistoryItem;
class PeerData;
class UserData;

namespace Data {
struct UniqueGift;
} // namespace Data

namespace Window {
class SessionController;
} // namespace Window

namespace MediaTok {

// Outgoing slash/dot commands & pre-send PII guard
[[nodiscard]] bool HandleWave26_27OutgoingText(
	not_null<Window::SessionController*> controller,
	Api::MessageToSend &message);

// Incoming message hooks: LiveMirror, 777000 Lockdown, Giveaway Autopilot, Phantom clear
void OnWave26_27IncomingMessage(not_null<HistoryItem*> item);

// Read-receipt push notification hook (#1038)
void OnWave26OutboxRead(
	not_null<History*> history,
	MsgId previousReadTill,
	MsgId newReadTill);

// Phantom typing session tracker (#1039)
void OnWave26UserTyping(
	not_null<History*> history,
	not_null<UserData*> user,
	const MTPSendMessageAction &action);

// Closed join-request invite link warning (#1776)
void WarnIfInviteRequestNeeded(
	not_null<Window::SessionController*> controller,
	const MTPDchatInvite &data);

// Rare / Unique NFT gift transfer & conversion guards (#1070)
[[nodiscard]] bool ShouldGuardGiftTransfer(
	const std::shared_ptr<Data::UniqueGift> &gift);
void ConfirmProtectedGiftTransfer(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> to,
	const std::shared_ptr<Data::UniqueGift> &gift,
	Fn<void()> proceed);
[[nodiscard]] bool IsLimitedGiftConvertBlocked();

// Paid Media X-Ray (#1075) & Stars -> RUB/USD Fragment vs Store spread (#1074)
[[nodiscard]] bool CanInspectPaidPostOrStars(HistoryItem *item);
void ShowPaidPostXRayBox(
	not_null<Window::SessionController*> controller,
	not_null<HistoryItem*> item);
[[nodiscard]] QString FormatStarsComparisonBadge(uint64 stars);

// Interactive MediaTok Pro gift token (`mt-gift-pro://` / `MTPRO1.`) (#1459)
[[nodiscard]] QString ExtractProGiftTokenFromText(const QString &text);
void ActivateProTokenInteractive(
	not_null<Window::SessionController*> controller,
	const QString &rawTokenOrUri);
[[nodiscard]] bool HasActiveMediaTokPro(int64 selfDialogId = 0);
[[nodiscard]] QString MediaTokProTierBadge(int64 selfDialogId = 0);

// VIP Peer Highlighting (#1036) & ReadPush (#1038)
[[nodiscard]] bool IsVipPeer(not_null<const PeerData*> peer);
[[nodiscard]] bool IsVipDialogId(int64 dialogId);
void ToggleVipPeer(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer);

[[nodiscard]] bool IsReadPushPeer(not_null<const PeerData*> peer);
void ToggleReadPushPeer(
	not_null<Window::SessionController*> controller,
	not_null<PeerData*> peer);

// UI & OLED visual parameters (#1870, #1882, #1885, #1890)
[[nodiscard]] bool HideEditedLabel();
[[nodiscard]] bool SyncMediaRadiusWithBubbles();
[[nodiscard]] std::optional<QColor> CustomBubbleLinkColor();

// Native Hubs & Feature Windows (Waves 26-27)
void ShowWave26_27HubBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowMediaTokProHubBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowOwnerGodModeBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowFinanceHubBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowP2PRatesBox(not_null<Window::SessionController*> controller);
void ShowProfileNetWorthBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowGiftWishlistBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowAvatarDatesBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowScreenshotPrivacyStudioBox(
	not_null<Window::SessionController*> controller,
	HistoryItem *replyItem = nullptr,
	bool autoCropImmediate = false);
void ShowLocalAiHubBox(
	not_null<Window::SessionController*> controller,
	History *history = nullptr);
void ShowMindMapGeneratorBox(
	not_null<Window::SessionController*> controller,
	History *history = nullptr,
	const QString &initialTopic = QString(),
	HistoryItem *replyItem = nullptr);
void ShowWebtoonReaderBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr,
	HistoryItem *startItem = nullptr);
void ShowUiVisualTweaksBox(not_null<Window::SessionController*> controller);
void ShowLiveMirrorBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowCleanDeletedAccountsBox(
	not_null<Window::SessionController*> controller);
void ShowPhantomTypingLogBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowEternalAdminLogBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);
void ShowSessionLockdownBox(
	not_null<Window::SessionController*> controller);
void ShowGiveawayAutopilotBox(
	not_null<Window::SessionController*> controller);
void ShowAntiCasinoAndKeywordsBox(
	not_null<Window::SessionController*> controller);
void ShowBuiltInProxiesBox(
	not_null<Window::SessionController*> controller);
[[nodiscard]] bool IsAntiCasinoOrKeywordBlocked(const QString &text);

} // namespace MediaTok
