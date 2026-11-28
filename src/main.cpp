#include <algorithm>
#include "GUI/CCControlExtension/CCScale9Sprite.h"
#include "Geode/platform/windows.hpp"
#include "Geode/ui/BasedButtonSprite.hpp"
#include "Geode/ui/Button.hpp"
#include "Geode/ui/Layout.hpp"
#include "Geode/utils/web.hpp"
#include <Geode/Geode.hpp>
#include <Geode/binding/CCMenuItemSpriteExtra.hpp>
#include <Geode/binding/GameToolbox.hpp>
#include <Geode/binding/FLAlertLayer.hpp>
#include <Geode/binding/GJUserScore.hpp>
#include <Geode/modify/ProfilePage.hpp>

using namespace geode::prelude;

class $modify(LegacyPage, ProfilePage) {
	bool init(int accountID, bool ownProfile) {
		if (!ProfilePage::init(accountID, ownProfile)) return false;

		// icon background and the border are already visible before the profile is loaded so we need to squash
		// their width to make it look properly

		updateProfileMenus();

		return true;
	}

	void loadPageFromUserInfo(GJUserScore* score) {
		ProfilePage::loadPageFromUserInfo(score);
		updateProfileMenus();
	}

	void fitStatsMenu() {
		auto stats = m_mainLayer->getChildByID("stats-menu");
		auto frame = m_mainLayer->getChildByID("icon-background");
		if (!stats || !frame) return;
		auto row = stats->getLayout<RowLayout>();
		if (!row) return;

		// This is the total mess, I was trying to make it in a bit more bearable way
		// but this is just the best way it looks ingame even though the code is dirty af

		auto bounds = frame->boundingBox();
		float left = bounds.getMinX();
		float right = bounds.getMaxX();
		float center = bounds.getMidX();
		row->ignoreInvisibleChildren(true);
		stats->setContentWidth(bounds.size.width);
		stats->updateLayout();

		float bottom = stats->getPositionY();
		float top = bottom;
		for (auto item : CCArrayExt<CCNode*>(stats->getChildren())) {
			if (!item->isVisible()) continue;
			auto box = item->boundingBox();
			bottom = std::min(bottom, m_mainLayer->convertToNodeSpace(
				stats->convertToWorldSpace(box.origin)).y);
			top = std::max(top, m_mainLayer->convertToNodeSpace(
				stats->convertToWorldSpace({box.getMaxX(), box.getMaxY()})).y);
		}

		for (auto id : {"socials-menu", "right-menu"}) {
			auto side = m_mainLayer->getChildByID(id);
			if (!side || !side->isVisible()) continue;
			for (auto button : CCArrayExt<CCNode*>(side->getChildren())) {
				if (!button->isVisible()) continue;
				const auto box = button->boundingBox();
				const auto low = m_mainLayer->convertToNodeSpace(side->convertToWorldSpace(box.origin));
				const auto high = m_mainLayer->convertToNodeSpace(
					side->convertToWorldSpace({box.getMaxX(), box.getMaxY()}));
				if (high.y <= bottom || low.y >= top) continue;
				if ((low.x + high.x) / 2 < center)
					left = std::max(left, high.x + row->getGap());
				else
					right = std::min(right, low.x - row->getGap());
			}
		}

		if (right <= left) return;
		stats->setContentWidth(right - left);
		stats->setPositionX(left + stats->getAnchorPoint().x * (right - left));
		stats->updateLayout();
	}

	void updateProfileMenus() {
		for (auto id : {"icon-background", "icon-background-border"}) {
			if (auto frame = typeinfo_cast<CCScale9Sprite*>(m_mainLayer->getChildByID(id))) {
				frame->setContentWidth(343.f);
			}
		}

		auto playerMenu = m_mainLayer->getChildByID("player-menu");
		if (!m_score || !playerMenu || playerMenu->getUserFlag("menus_updated"_spr)) return;
		playerMenu->setUserFlag("menus_updated"_spr);

		playerMenu->setScale(0.975f);
		auto ship = playerMenu->getChildByID("player-ship");
		auto jetpack = playerMenu->getChildByID("player-jetpack");
		if (ship && jetpack) {
			ship->setVisible(true);
			jetpack->setVisible(false);
			playerMenu->updateLayout();
		}

		bool removeNotifications = Mod::get()->getSettingValue<bool>("remove-notifications");

		if (removeNotifications && m_ownProfile) {
			auto bottomMenu = m_mainLayer->getChildByID("bottom-menu");
			auto notifButton = bottomMenu ? bottomMenu->getChildByID("notifications-button") : nullptr;
			if (notifButton) {
				notifButton->setVisible(false);
				if (auto layout = bottomMenu->getLayout<RowLayout>()) layout->setGap(30.f);
				bottomMenu->updateLayout();
			}
		}

		if (Mod::get()->getSettingValue<bool>("disable-followers")) {
			if (auto statsMenu = m_mainLayer->getChildByID("stats-menu")) {
				for (auto id : {"followers-label-container", "followers-icon"}) {
					if (auto node = statsMenu->getChildByID(id)) node->setVisible(false);
				}
				statsMenu->updateLayout();
			}
		}

		auto socialsMenu = m_mainLayer->getChildByID("socials-menu");
		if (socialsMenu && Mod::get()->getSettingValue<bool>("replace-buttons-menu")) {
			auto rightMenu = m_mainLayer->getChildByID("right-menu");
			auto frame = m_mainLayer->getChildByID("icon-background");
			if (rightMenu && frame) {
				// i used to just move it by coordinates but when refreshing it would move left again and again
				// instead of hardcoding the position that may work unexpectedly on different screen sizes i came up with
				// a solution like this
				auto bounds = frame->boundingBox();
				float leftColumnX = 2.f * bounds.getMidX() - socialsMenu->getPositionX();
				rightMenu->setPosition({leftColumnX, bounds.getMidY()});
			}
		}

		bool separateSocials = Mod::get()->getSettingValue<bool>("separate-socials");

		auto socialsButton = socialsMenu ? socialsMenu->getChildByID("socials-button") : nullptr;
		int added = 0;

		if (separateSocials && socialsButton) {
			auto addSocial = [this, socialsMenu](const char* frame, const char* prefix, std::string handle) {
				// checking if the url handle is empty and if it is not building a button
        		if (handle.starts_with('@')) handle.erase(0, 1);
				if (handle.empty()) return false;

        		auto button = Button::createWithSpriteFrameName(
            		frame,
            		[url = prefix + handle](Button*) {
                		web::openLinkInBrowser(url);
            		}
        		);
        		if (!button) return false;

        		socialsMenu->addChild(button);
				m_buttons->addObject(button);
        		return true;
    		};

    		auto score = this->m_score;
    		const auto& youtube = score->m_youtubeURL;
    		const bool isChannelId = youtube.size() == 24 && youtube.starts_with("UC");

			// here im counting the amount of socials added to squash the stats menu if more than 1
			// i hate squashing stats menu BTW

    		added = addSocial(
        		"gj_ytIcon_001.png",
        		isChannelId ? "https://www.youtube.com/channel/" : "https://www.youtube.com/@",
        		youtube
    		);
    		added += addSocial("gj_twIcon_001.png", "https://www.twitter.com/", score->m_twitterURL);
    		added += addSocial("gj_twitchIcon_001.png", "https://www.twitch.tv/", score->m_twitchURL);
    		added += addSocial("gj_instaIcon_001.png", "https://www.instagram.com/", score->m_instagramURL);
    		added += addSocial("gj_tiktokIcon_001.png", "https://www.tiktok.com/@", score->m_tiktokURL);

    		if (added) {
        		socialsButton->setVisible(false);
        		socialsMenu->setContentWidth(31.5f);
        		socialsMenu->updateLayout();
    		}
		}

		if (added > 1 || Mod::get()->getSettingValue<bool>("squash-stats-menu")) {
			fitStatsMenu();
		}

		if (!this->m_ownProfile) {
			// changing report button appearance, rob was that so hard to make it look like this instead of A STUPID CIRCLED SPRITE THAT STANDS OUT???
			if (auto menu = m_mainLayer->getChildByID("bottom-menu")) {
				auto reportBtn = typeinfo_cast<CCMenuItemSpriteExtra*>(menu->getChildByID("report-button"));

				if (reportBtn) {
					if (auto sprite = AccountButtonSprite::createWithSpriteFrameName(
						"exMark_001.png", 1.f, AccountBaseColor::Gray, AccountBaseSize::Normal
					)) {
						sprite->getTopNode()->setScale(0.665f);
						sprite->setScale(0.75f);
						reportBtn->setSprite(sprite);
						menu->updateLayout();
					}
				}
			}
		}
	}

	void onIconInfo(CCObject* sender) {
    	auto button = typeinfo_cast<CCMenuItemSpriteExtra*>(sender);
    	if (button) {
        	auto menu = button->getParent();
        	const auto& id = button->getID();

			// Before 2.209 there was a mechanic where you click on ship and it shows your jetpack and the other way around.
			// I reimplemented this but kept new callbacks for other icons.
			// Because why would I want to remove the callbacks from them LOL its convenient.
			// maybe shouldve made a setting for this but whatever

        	if (menu && menu->getID() == "player-menu" &&
            	(id == "player-ship" || id == "player-jetpack")) {
            	const bool showJetpack = id == "player-ship";
            	auto next = menu->getChildByID(
                	showJetpack ? "player-jetpack" : "player-ship"
            	);

            	if (next) {
                	next->setPosition(button->getPosition());
                	next->setScale(button->getScale());
                	button->setVisible(false);
                	next->setVisible(true);
                	return;
            	}
        	}
    	}

    	ProfilePage::onIconInfo(sender);
	}

	void onInfo(CCObject* sender) {
		// So if the followers are disabled I needed to show them somewhere and I decided to do this in info button at the top.
		// this causes crashes on Debug mode btw so only Release or RelWithDebInfo. That's just for me to not forget.
		auto score = m_score;
		if (!score || !Mod::get()->getSettingValue<bool>("disable-followers")) {
			ProfilePage::onInfo(sender);
			return;
		}

		auto text = fmt::format(
			"<cy>Stars:</c> {}\n"
			"<cp>Moons:</c> {}\n"
			"<cc>Diamonds:</c> {}\n"
			"<co>Secret Coins:</c> {}\n"
			"<cy>User Coins:</c> {}\n"
			"<cr>Demons:</c> {}\n"
			"<cb>Followers:</c> {}\n"
			"<cg>Creator Points:</c> {}",
			GameToolbox::pointsToString(score->m_stars),
			GameToolbox::pointsToString(score->m_moons),
			GameToolbox::pointsToString(score->m_diamonds),
			GameToolbox::pointsToString(score->m_secretCoins),
			GameToolbox::pointsToString(score->m_userCoins),
			GameToolbox::pointsToString(score->m_demons),
			GameToolbox::pointsToString(score->m_followerCount),
			GameToolbox::pointsToString(score->m_creatorPoints)
		);

		if (!score->m_discordUsername.empty()) {
			const auto& username = score->m_discordUsername;
			text += fmt::format(
				"\n<cb>Discord:</c> {}{}",
				username.starts_with('@') ? "" : "@", username
			);
		}

		if (auto alert = FLAlertLayer::create(
				nullptr, score->m_userName.c_str(), text, "OK", nullptr, 300.f)) {
			alert->show();
		}
	}
};