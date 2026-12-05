// This is the source code of AyuGram for Desktop.
//
// We do not and cannot prevent the use of our code,
// but be respectful and credit the original author.
//
// Copyright @Radolyn, 2026
#include "ayu/ui/settings/settings_main.h"

#include "settings/sections/settings_main.h"
#include "lang_auto.h"
#include "ayu/ayu_settings.h"
#include "ayu/features/mediatok/mediatok_features.h"
#include "ayu/features/mediatok/mediatok_waves.h"
#include "ayu/ui/ayu_logo.h"
#include "ayu/ui/settings/settings_appearance.h"
#include "ayu/ui/settings/settings_ayu.h"
#include "ayu/ui/settings/settings_chats.h"
#include "ayu/ui/settings/settings_filters.h"
#include "ayu/ui/settings/settings_general.h"
#include "ayu/ui/settings/settings_mediatok.h"
#include "ayu/ui/settings/settings_other.h"
#include "core/version.h"
#include "settings/settings_builder.h"
#include "settings/settings_common.h"
#include "styles/style_ayu_settings.h"
#include "styles/style_layers.h"
#include "styles/style_menu_icons.h"
#include "styles/style_settings.h"
#include "ui/painter.h"
#include "ui/widgets/buttons.h"
#include "ui/widgets/labels.h"
#include "ui/wrap/vertical_layout.h"
#include "window/window_session_controller.h"
#include "window/window_session_controller_link_info.h"

#include <QDesktopServices>

namespace Settings {

using namespace Builder;

namespace {

void BuildLogo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		auto logo = object_ptr<Ui::RpWidget>(ctx.container);
		const auto logoRaw = logo.data();
		logoRaw->resize(
			QSize(st::settingsCloudPasswordIconSize,
				st::settingsCloudPasswordIconSize));
		logoRaw->setNaturalWidth(st::settingsCloudPasswordIconSize);
		logoRaw->paintRequest(
		) | rpl::on_next([=] {
			auto p = QPainter(logoRaw);
			const auto image = AyuAssets::currentAppLogoPad();
			if (!image.isNull()) {
				const auto size = st::settingsCloudPasswordIconSize;
				const auto scaled = image.scaled(
					size * style::DevicePixelRatio(),
					size * style::DevicePixelRatio(),
					Qt::KeepAspectRatio,
					Qt::SmoothTransformation);
				p.drawImage(QRect(0, 0, size, size), scaled);
			}
		}, logoRaw->lifetime());
		return { .widget = std::move(logo), .align = style::al_top };
	});
}

void BuildVersionInfo(SectionBuilder &builder) {
	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				rpl::single(
					QString("MediaTok v")
					+ QString::fromLatin1(AppVersionStr)),
				st::boxTitle),
			.align = style::al_top,
		};
	});

	builder.addSkip();

	builder.add([](const WidgetContext &ctx) -> SectionBuilder::WidgetToAdd {
		return {
			.widget = object_ptr<Ui::FlatLabel>(
				ctx.container,
				tr::ayu_SettingsDescription(),
				st::centeredBoxLabel),
			.align = style::al_top,
		};
	});
}

void BuildCategories(SectionBuilder &builder) {
	builder.addSkip();
	builder.addSkip();
	builder.addSkip();
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	builder.addSubsectionTitle(tr::ayu_CategoriesHeader());

	MediaTok::BindSectionCustomIcon(
		builder.addSectionButton({
			.title = rpl::single(u"MediaTok: AI, Видео, Войсмод"_q),
			.targetSection = AyuMediaTok::Id(),
			.icon = { &st::menuIconPremium },
		}),
		u"section/mediatok"_q);
	MediaTok::BindSectionCustomIcon(
		builder.addSectionButton({
			.title = rpl::single(u"Режим призрака и скрытность"_q),
			.targetSection = AyuGhost::Id(),
			.icon = { &st::menuIconGroupReactions },
		}),
		u"section/ghost"_q);
	MediaTok::BindSectionCustomIcon(
		builder.addSectionButton({
			.title = tr::ayu_CategoryFilters(),
			.targetSection = AyuFilters::Id(),
			.icon = { &st::menuIconTagFilter },
		}),
		u"section/filters"_q);
	MediaTok::BindSectionCustomIcon(
		builder.addSectionButton({
			.title = tr::ayu_CategoryGeneral(),
			.targetSection = AyuGeneral::Id(),
			.icon = { &st::menuIconShowAll },
		}),
		u"section/general"_q);
	MediaTok::BindSectionCustomIcon(
		builder.addSectionButton({
			.title = tr::ayu_CategoryAppearance(),
			.targetSection = AyuAppearance::Id(),
			.icon = { &st::menuIconPalette },
		}),
		u"section/appearance"_q);
	MediaTok::BindSectionCustomIcon(
		builder.addSectionButton({
			.title = tr::ayu_CategoryChats(),
			.targetSection = AyuChats::Id(),
			.icon = { &st::menuIconChatBubble },
		}),
		u"section/chats"_q);
	MediaTok::BindSectionCustomIcon(
		builder.addSectionButton({
			.title = tr::ayu_CategoryOther(),
			.targetSection = AyuOther::Id(),
			.icon = { &st::menuIconFave },
		}),
		u"section/other"_q);
}

void BuildLinks(SectionBuilder &builder) {
	builder.addSkip();
	builder.addDivider();
	builder.addSkip();

	builder.addSubsectionTitle(rpl::single(u"MediaTok"_q));

	const auto controller = builder.controller();

	builder.addButton({
		.id = u"mediatok/showcase"_q,
		.title = rpl::single(u"Витрина топ-фич MediaTok"_q),
		.icon = { &st::menuIconPremium },
		.label = rpl::single(u"Топ"_q),
		.onClick = [=] {
			if (controller) {
				MediaTok::ShowFeatureShowcaseBox(controller);
			}
		},
	});
	builder.addButton({
		.id = u"mediatok/help"_q,
		.title = rpl::single(u"Палитра команд MediaTok (.cmd)"_q),
		.icon = { &st::menuIconInfo },
		.label = rpl::single(u"Открыть"_q),
		.onClick = [=] {
			if (controller) {
				MediaTok::ShowCommandPaletteBox(controller);
			}
		},
	});
	builder.addButton({
		.id = u"mediatok/github"_q,
		.title = rpl::single(u"Репозиторий MediaTok"_q),
		.icon = { &st::menuIconChannel },
		.label = rpl::single(QString("GitHub")),
		.onClick = [=] {
			QDesktopServices::openUrl(
				QString("https://github.com/ownersavesociety/MediaTok-Windows"));
		},
	});
	builder.addButton({
		.id = u"mediatok/releases"_q,
		.title = rpl::single(u"Релизы и обновления"_q),
		.icon = { &st::menuIconArchive },
		.label = rpl::single(QString("Releases")),
		.onClick = [=] {
			QDesktopServices::openUrl(
				QString("https://github.com/ownersavesociety/MediaTok-Windows/releases"));
		},
	});

	builder.addSkip();
}

const auto kMeta = BuildHelper({
	.id = AyuMain::Id(),
	.parentId = MainId(),
	.title = &tr::ayu_AyuPreferences,
	.icon = &st::menuIconPremium,
}, [](SectionBuilder &builder) {
	BuildLogo(builder);
	builder.addSkip();
	BuildVersionInfo(builder);
	BuildCategories(builder);
	BuildLinks(builder);
});

} // namespace

rpl::producer<QString> AyuMain::title() {
	return rpl::single(QString(""));
}

AyuMain::AyuMain(
	QWidget *parent,
	not_null<Window::SessionController*> controller)
: Section(parent, controller) {
	setupContent();
}

void AyuMain::setupContent() {
	const auto content = Ui::CreateChild<Ui::VerticalLayout>(this);
	build(content, kMeta.build);
	Ui::ResizeFitChild(this, content);
}

Type AyuMainId() {
	return AyuMain::Id();
}

} // namespace Settings
