// This is part of MediaTok Desktop — Feature Showcase & Quick-Start Hub.
#include "ayu/features/mediatok/mediatok_features.h"

#include "ayu/features/mediatok/mediatok_fonts.h"
#include "ayu/features/mediatok/mediatok_langs.h"
#include "ayu/features/mediatok/mediatok_wallets.h"
#include "ayu/features/mediatok/mediatok_wave26_27.h"
#include "ayu/features/mediatok/mediatok_waves.h"
#include "base/weak_ptr.h"
#include "styles/style_boxes.h"
#include "styles/style_info.h"
#include "styles/style_layers.h"
#include "styles/style_settings.h"
#include "ui/layers/generic_box.h"
#include "ui/vertical_list.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"

#include <QtCore/QPointer>

namespace MediaTok {

void ShowFeatureShowcaseBox(not_null<Window::SessionController*> controller) {
	const auto weakCtrl = base::make_weak(controller);
	controller->show(Box([=](not_null<Ui::GenericBox*> box) {
		box->setTitle(rpl::single(u"Витрина топ-фич MediaTok"_q));
		box->setWidth(st::boxWideWidth);

		const auto weakBox = QPointer<Ui::GenericBox>(box.get());
		const auto container = box->verticalLayout();

		box->addRow(object_ptr<Ui::FlatLabel>(
			container,
			rpl::single(u"Все ключевые модули MediaTok Desktop в одном окне (билд #%1). Нажмите на любой инструмент для мгновенного открытия или используйте команду .cmd в чате."_q
				.arg(CurrentWindowsBuildNumber())),
			st::boxDividerLabel));

		const auto addAction = [&](
				const QString &title,
				Fn<void(not_null<Window::SessionController*>)> handler) {
			container->add(object_ptr<Ui::SettingsButton>(
				container,
				rpl::single(title),
				st::infoProfileButton))->setClickedCallback([=] {
				if (weakBox) {
					weakBox->closeBox();
				}
				if (const auto ctrl = weakCtrl.get()) {
					handler(ctrl);
				}
			});
		};

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Крипто, NFT и Финансы"_q));

		addAction(
			u"Кошельки Gram (@gram), CryptoBot (@send) и xRocket"_q,
			[](not_null<Window::SessionController*> c) {
				ShowCryptoWalletsHubBox(c, nullptr);
			});
		addAction(
			u"Кошелёк Tonkeeper (визуал + TonAPI)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowTonkeeperWalletBox(c, nullptr);
			});
		addAction(
			u"Оценка профиля и подарков (.networth • 90 коллекций NFT)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowProfileNetWorthBox(c, nullptr);
			});
		addAction(
			u"Финансовый хаб и P2P-курсы (.finance / .p2p)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowFinanceHubBox(c, nullptr);
			});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Приватность, Безопасность и Сеть"_q));

		addAction(
			u"Защита сессий 777000 и Lockdown (.lockdown)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowSessionLockdownBox(c);
			});
		addAction(
			u"Встроенные рабочие прокси MTProto / SOCKS5 (1 тап)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowBuiltInProxiesBox(c);
			});
		addAction(
			u"Анти-казино и фильтр ключевых слов"_q,
			[](not_null<Window::SessionController*> c) {
				ShowAntiCasinoAndKeywordsBox(c);
			});
		addAction(
			u"Теневой игнор пользователей и каналов"_q,
			[](not_null<Window::SessionController*> c) {
				ShowShadowIgnoreManagerBox(c);
			});
		addAction(
			u"Таймеры автоудаления исходящих (.autodel • активных: %1)"_q
				.arg(ActiveAutoDeleteTimerCount()),
			[](not_null<Window::SessionController*> c) {
				ShowAutoDeleteTimerBox(c, nullptr);
			});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Юзербот, ИИ и Автоматизация"_q));

		addAction(
			u"Центр Волн 26–27 (Юзербот, Pro, ИИ, Webtoon, AdminLog)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowWave26_27HubBox(c, nullptr);
			});
		addAction(
			u"Хаб Волн 19–25 (Синхронизация, Апскейл, Подарки)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowWavesHubBox(c, nullptr);
			});
		addAction(
			u"Палитра всех команд MediaTok (.cmd)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowCommandPaletteBox(c, nullptr);
			});
		addAction(
			u"Локальный ИИ и Майнд-карты чатов (.localai / .mindmap)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowLocalAiHubBox(c, nullptr);
			});
		addAction(
			u"Автопилот розыгрышей и Вечный Админ-лог (.giveaways / .adminlog)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowGiveawayAutopilotBox(c);
			});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Оформление, Шрифты и Профиль"_q));

		addAction(
			u"Студия шрифтов (80+ шрифтов • 32 стиля чата • .ttf редактор)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowFontsStudioBox(c, 0);
			});
		addAction(
			u"Языковая студия (66 паков + редактор 8669 фраз • правок: %1)"_q
				.arg(LangOverrideCount()),
			[](not_null<Window::SessionController*> c) {
				ShowLanguageStudioBox(c, 0);
			});
		addAction(
			u"Студия галочек прочтения (%1)"_q.arg(CheckmarkStyleSummary()),
			[](not_null<Window::SessionController*> c) {
				ShowCheckmarkStudioBox(c);
			});
		addAction(
			u"Иконки разделов меню (кастомных PNG: %1)"_q.arg(CustomSectionIconCount()),
			[](not_null<Window::SessionController*> c) {
				ShowSectionIconStudioBox(c);
			});
		addAction(
			u"Визуал, OLED и кастомные ссылки пузырей"_q,
			[](not_null<Window::SessionController*> c) {
				ShowUiVisualTweaksBox(c);
			});
		addAction(
			u"Интеграции профиля (Steam, Discord, Spotify, Баннер 4K)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowIntegrationsManagerBox(c, nullptr);
			});

		Ui::AddSkip(container);
		Ui::AddDivider(container);
		Ui::AddSkip(container);
		Ui::AddSubsectionTitle(container, rpl::single(u"Обновления и Справка"_q));

		addAction(
			u"Центр обновлений MediaTok Desktop (#%1 • SHA-256)"_q
				.arg(CurrentWindowsBuildNumber()),
			[](not_null<Window::SessionController*> c) {
				ShowUpdateCenterBox(c);
			});
		addAction(
			u"Шпаргалка команд MediaTok (.help)"_q,
			[](not_null<Window::SessionController*> c) {
				ShowHelpBox(c);
			});

		box->addButton(rpl::single(u"Закрыть"_q), [=] {
			if (weakBox) {
				weakBox->closeBox();
			}
		});
	}));
}

} // namespace MediaTok
