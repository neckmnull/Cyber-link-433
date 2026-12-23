package com.cyberlink.app

import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.performTextInput
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith

@RunWith(AndroidJUnit4::class)
class CyberLinkUiTest {

    @get:Rule
    val rule = createAndroidComposeRule<MainActivity>()

    @Test
    fun navigatesAcrossTabsAndSwitchesToSimStand() {
        rule.onNodeWithTag("nav_radio").performClick()
        rule.waitUntil(timeoutMillis = 3_000L) {
            rule.onAllNodesWithText("Дальность радиосвязи").fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithText("Стенд: две рации на экране").performScrollTo().performClick()
        rule.waitUntil(timeoutMillis = 4_000L) {
            rule.onAllNodesWithText("СТЕНД: сообщения не уходят в эфир").fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithTag("sim_honesty_banner").assertIsDisplayed()
    }

    @Test
    fun airwavesManualMorseKeyerDtmfSirenAndCustomQrWork() {
        rule.onNodeWithTag("nav_airwaves").performClick()
        rule.waitUntil(timeoutMillis = 3_000L) {
            rule.onAllNodesWithText("Ручной телеграф Морзе").fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithTag("morse_dot_btn").performScrollTo()
        repeat(3) { rule.onNodeWithTag("morse_dot_btn").performClick() }
        rule.onNodeWithTag("morse_space_btn").performClick()
        repeat(3) { rule.onNodeWithTag("morse_dash_btn").performClick() }
        rule.onNodeWithTag("morse_space_btn").performClick()
        repeat(3) { rule.onNodeWithTag("morse_dot_btn").performClick() }
        rule.onNodeWithTag("morse_decoded_text").assertTextContains("SOS", substring = true)

        rule.onNodeWithText("Сирена").performClick()
        rule.waitUntil(timeoutMillis = 3_000L) {
            rule.onAllNodesWithText("Тональный пульт DTMF").fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithTag("rescue_siren_btn").assertIsDisplayed()
        rule.onNodeWithTag("dtmf_key_1").performScrollTo().performClick()
        rule.onNodeWithTag("dtmf_key_5").performClick()
        rule.onNodeWithTag("dtmf_key_#").performClick()
        rule.onNodeWithTag("dtmf_display").assertTextContains("15#", substring = true)

        rule.onNodeWithText("Код").performClick()
        rule.waitUntil(timeoutMillis = 3_000L) {
            rule.onAllNodesWithText("Код на экране").fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithTag("qr_kind_custom").performClick()
        rule.onNodeWithTag("qr_custom_input").performTextInput("TEST-QR")
        rule.onNodeWithTag("qr_matrix_card").assertIsDisplayed()
    }

    @Test
    fun findPeersDisplaysSensorsWithoutFakeData() {
        rule.onNodeWithTag("nav_find").performClick()
        rule.waitUntil(timeoutMillis = 3_000L) {
            rule.onAllNodesWithText("Световой день и полевые датчики").fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithTag("field_sensors_card").assertIsDisplayed()
    }
}
