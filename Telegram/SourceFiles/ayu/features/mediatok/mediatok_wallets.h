// This is part of MediaTok (AyuGramPlus fork) — Gram (@gram), CryptoBot (@send) & xRocket (@xrocket) Visual + Real Wallets Suite.
#pragma once

#include "api/api_common.h"
#include "base/basic_types.h"

#include <QtCore/QString>

class PeerData;

namespace Window {
class SessionController;
} // namespace Window

namespace MediaTok {

enum class CryptoWalletProvider {
	Gram,
	CryptoBot,
	XRocket,
};

void ShowCryptoWalletSuiteBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer,
	CryptoWalletProvider provider);

void ShowCryptoWalletsHubBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);

void ShowTonkeeperWalletBox(
	not_null<Window::SessionController*> controller,
	PeerData *peer = nullptr);

[[nodiscard]] bool HandleCryptoWalletOutgoingCommand(
	not_null<Window::SessionController*> controller,
	Api::MessageToSend &message,
	const QString &cmd,
	const QString &rest);

} // namespace MediaTok
