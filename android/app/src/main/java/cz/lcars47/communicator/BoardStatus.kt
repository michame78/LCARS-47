package cz.lcars47.communicator

internal fun commandLabel(pending: Int, unconfirmed: Int, command: Int, result: Int): String {
    val id = when {
        pending != 0 -> pending
        unconfirmed != 0 -> unconfirmed
        else -> command
    }
    if (id == 0) return ""
    val text = when {
        pending != 0 -> "Čekám na ESP"
        unconfirmed != 0 -> "Bez potvrzení"
        result == 0 -> "Provedeno"
        result == 1 -> "Blokováno"
        result == 2 -> "Chyba uložení"
        else -> "Bez potvrzení"
    }
    return "$text · ${id.toString().padStart(2, '0')}"
}

internal fun visiblePage(page: Int, overlay: Int): String = when (overlay) {
    0 -> listOf("BRIDGE", "TRI", "ASTRO", "OPS", "LOG", "SYSTEM", "SCAN").getOrNull(page) ?: "?"
    1 -> "Menu"
    2 -> "Systémový panel"
    3 -> "Stolní hodiny"
    4 -> "Starbase"
    5 -> "Styl"
    6 -> "Komunikátor"
    else -> "Další panel"
}
