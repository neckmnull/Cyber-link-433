package com.cyberlink.app.core

import kotlin.math.roundToInt

/**
 * Plain Russian copy for the default Simple mode.
 * Contains zero radio-engineering abbreviations (validated by unit tests).
 */
object HumanCopy {
    const val NO_DATA = "нет данных"
    const val SIM_BANNER = "СТЕНД: сообщения не уходят в эфир"

    val quickPhrases = listOf(
        "Я в порядке",
        "Где вы?",
        "Жду на месте",
        "Иду к вам",
        "Нужна помощь",
    )

    val ttlOptions: List<Pair<Int, String>> = listOf(
        0 to "Выкл",
        60 to "1 мин",
        900 to "15 мин",
        3600 to "1 час",
    )

    val fieldMarkLabels: Map<String, String> = linkedMapOf(
        "camp" to "Лагерь",
        "water" to "Вода",
        "hazard" to "Опасность",
        "relay" to "Точка связи",
    )

    val checkInStatusLabels: Map<String, String> = linkedMapOf(
        "ok" to "Всё в норме",
        "move" to "В пути",
        "rest" to "На привале",
        "help" to "Нужна помощь",
    )

    val medUrgencyLabels: Map<String, String> = linkedMapOf(
        "red" to "Экстренно",
        "yellow" to "Срочно",
        "green" to "Ходячий",
    )

    val medInjuryPresets: List<String> = listOf(
        "Травма ноги",
        "Переохлаждение",
        "Ожог",
        "Обезвоживание",
    )

    fun isValidPin(pin: String): Boolean = pin.length == 4 && pin.all { it in '0'..'9' }

    fun ttlLabel(seconds: Int): String =
        ttlOptions.firstOrNull { it.first == seconds }?.second ?: "Выкл"

    fun rangeLabel(range: String?): String = when (range) {
        "near" -> "Обычная"
        "far" -> "Дальняя"
        else -> NO_DATA
    }

    fun rangeStateLabel(rangeState: String?): String = when (rangeState) {
        "ok" -> "в норме"
        "asking" -> "запрос второй рации…"
        "checking" -> "проверка связи…"
        "failed" -> "не удалось — вернулись назад"
        else -> NO_DATA
    }

    /** TalkBack content description for message delivery state. "Доставлено" only for TxAck. */
    fun deliveryTickDescription(outbox: Boolean, msg: RadioMessage?): String? = when {
        outbox -> "В очереди на отправку"
        msg == null || msg.status == MsgStatus.Rx || msg.status == MsgStatus.SosRx -> null
        msg.status == MsgStatus.TxAck -> "Доставлено"
        msg.status == MsgStatus.TxFail -> "Не доставлено"
        msg.status == MsgStatus.SosTx -> "Маяк SOS передан в эфир, без подтверждения"
        msg.status == MsgStatus.Unknown -> "Статус неизвестен"
        msg.queueReason.isNotEmpty() -> "В очереди на отправку"
        else -> "Отправлено, ждём подтверждение"
    }

    fun translateFirmwareReply(raw: String?): String {
        val text = raw.orEmpty().trim()
        Regex("""Неверный PIN \((\d+)/(\d+)\)""").find(text)?.let { m ->
            val left = (m.groupValues[2].toIntOrNull() ?: 5) - (m.groupValues[1].toIntOrNull() ?: 0)
            return "Код не подошёл. Осталось попыток: $left"
        }
        return when {
            text.contains("лимит PIN", ignoreCase = true) -> "Слишком много попыток: рация стёрла ключи"
            text.contains("ровно 4", ignoreCase = true) || text.contains("PIN >= 4", ignoreCase = true) ->
                "Нужен PIN из 4 цифр; PIN-код при принуждении должен отличаться от обычного"
            text.contains("Ждём ACK", ignoreCase = true) -> "Рация ещё отправляет прошлое сообщение — это уйдёт следом"
            text.contains("спарьте", ignoreCase = true) || text.contains("E2EE", ignoreCase = true) -> "Рации ещё не подружены"
            text.contains("длина", ignoreCase = true) || text.contains("UTF-8", ignoreCase = true) -> "Сообщение слишком длинное или содержит недопустимые символы"
            text.contains("разблокируйте", ignoreCase = true) -> "Сначала введите код-пароль"
            text.contains("не поддерживает", ignoreCase = true) -> "Эта рация пока так не умеет"
            text.contains("Нет связи", ignoreCase = true) || text.contains("не отвечает", ignoreCase = true) -> "Нет связи с рацией"
            text.isNotEmpty() -> text
            else -> "Не получилось. Попробуйте ещё раз"
        }
    }

    enum class LinkTone { Good, Warn, Bad }

    /**
     * "На связи" only from last_rx_s: under 120 s "на связи", otherwise "слышали N мин назад", null = "ещё не слышали".
     */
    fun peerStatus(state: NodeState, connectionError: String?): Pair<LinkTone, String> {
        if (connectionError != null) return LinkTone.Bad to "нет связи с рацией"
        if (!state.e2ee) return LinkTone.Warn to "рации ещё не подружены"
        if (state.antennaOn == false) return LinkTone.Warn to "нет сигнала · сообщение уйдёт автоматически при связи"
        val lastRx = state.lastRxS ?: return LinkTone.Warn to "ещё не слышали"
        return if (lastRx < 120) {
            LinkTone.Good to "на связи"
        } else {
            val mins = maxOf(1, lastRx / 60)
            LinkTone.Warn to "слышали $mins мин назад"
        }
    }

    fun signalLevel(rssi: Int?): Int = when {
        rssi == null -> -1
        rssi > -90 -> 4
        rssi > -105 -> 3
        rssi > -118 -> 2
        rssi > -128 -> 1
        else -> 0
    }

    fun signalWord(level: Int): String = when (level) {
        4 -> "Сигнал: отличный"
        3 -> "Сигнал: хороший"
        2 -> "Сигнал: слабый"
        1 -> "Сигнал: очень слабый"
        0 -> "Сигнал: нет"
        else -> "Сила сигнала: $NO_DATA"
    }

    fun distanceText(meters: Double): String =
        if (meters < 1000.0) {
            "${(meters / 10.0).roundToInt() * 10} м"
        } else {
            val km = meters / 1000.0
            if (km < 10.0) String.format(java.util.Locale.US, "%.1f км", km) else "${km.roundToInt()} км"
        }

    fun batterySummary(state: NodeState): String = when (state.batPresent) {
        null -> "Батарея: $NO_DATA"
        false -> "Питание от провода"
        true -> state.batPct?.let { "Батарея $it%" } ?: "Батарея: $NO_DATA"
    }

    fun allSimplePhrasesForGuard(): List<String> = listOf(
        "Чаты",
        "Где свои",
        "Рация",
        "Поиск",
        "Все",
        "Личные",
        "В очереди",
        "Новый секретный чат",
        "Подружить рации",
        "Ищем вторую рацию…",
        "Нажмите «Подружить» на второй рации — она должна лежать рядом.",
        "Проверка ключа шифрования",
        "Сравните узор и цифры с экраном второй рации",
        "Совпадает",
        "Отмена",
        "Антенна выключена рычажком сверху рации",
        "Радиоблок не вставлен в отсек снизу",
        "Замена батареи: память держится ещё 18 сек",
        "Геопозиция",
        "Рисунок или схема",
        "Исчезающее сообщение",
        "Сигнал SOS",
        "Проведите вправо — SOS",
        "Вести по стрелке",
        "Искать по силе сигнала",
        "Тихий режим",
        "Сменить батарейки",
        "Подружить заново",
        "Инженерный режим",
        "Придумайте код-пароль",
        "Введите код-пароль",
        "PIN-код при принуждении",
        "на связи",
        "ещё не слышали",
        "слышали 3 мин назад",
        "нет сигнала · сообщение уйдёт автоматически при связи",
        "Радиоэфир",
        "Световой маяк",
        "Звуковой модем",
        "Код на экране",
        "Отметка статуса",
        "Написать в чат",
        "Световой и звуковой маяк",
        "Медкарта",
        "Метеосводка датчиков",
        "Опрос группы",
        "Маршрут и трек",
        "Поисковый свисток",
        "Телеграфный ключ",
        "Озвучка голосом",
        "Лагерь",
        "Поход",
        "Стелс",
        "Спасение",
        "Солнце и закат",
        "Барометр и высота",
        NO_DATA,
        SIM_BANNER,
    ) + quickPhrases + ttlOptions.map { it.second } + fieldMarkLabels.values + checkInStatusLabels.values + medUrgencyLabels.values + medInjuryPresets
}
