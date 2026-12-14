package cz.lcars47.communicator

internal object Panel {
    private fun String.fits(range: IntRange) = '\u0000' !in this && toByteArray().size in range

    fun config(ssid: String, pass: String, city: String, lat: String, lon: String): Map<String,Any> {
        val data = mutableMapOf<String,Any>("op" to "config")
        if (ssid.isNotEmpty() || pass.isNotEmpty()) {
            require(ssid.fits(1..32) && pass.fits(8..63)) { "Síť: 1–32 bajtů, heslo: 8–63 bajtů." }
            data["ssid"] = ssid; data["pass"] = pass
        }
        if (city.isNotBlank() || lat.isNotBlank() || lon.isNotBlank()) {
            fun number(s: String) = s.trim().replace(',', '.').toDoubleOrNull() ?: Double.NaN
            val x = number(lat); val y = number(lon)
            require(city.trim().fits(1..31) && x in -90.0..90.0 && y in -180.0..180.0) {
                "Zadej město (do 31 bajtů), šířku ±90 a délku ±180."
            }
            data["city"] = city.trim(); data["lat"] = x; data["lon"] = y
        }
        require(data.size > 1) { "Vyplň síť nebo polohu." }
        return data
    }

    fun command(op: String, text: String = "", index: Int = -1): Map<String,Any> {
        val data = mutableMapOf<String,Any>("op" to op)
        when (op) {
            "add", "message" -> {
                val limit = if (op == "add") 47 else 219
                require(text.trim().fits(1..limit)) { "Text musí mít 1–$limit bajtů UTF-8." }
                data["body"] = text.trim()
            }
            "toggle", "del" -> { require(index in 0..3); data["value"] = index }
            else -> require(op in setOf("warp", "normal", "alert"))
        }
        return data
    }

    fun pair(host: String): String {
        if (host.isBlank()) return "pair:"
        val ip = host.trim().split('.').map { it.toIntOrNull() ?: -1 }
        require(ip.size == 4 && ip.all { it in 0..255 } && ip.joinToString(".") == host.trim() &&
            (ip[0] == 10 || ip[0] == 172 && ip[1] in 16..31 || ip[0] == 192 && ip[1] == 168)) {
            "Použij soukromou IPv4 adresu nebo nech pole prázdné."
        }
        return "pair:" + host.trim()
    }

    const val MAX = 3145728 + 192
    fun image(bytes: ByteArray) = bytes.size in (4096 + 192)..MAX && String(bytes, 0, 8, Charsets.US_ASCII) == "LC47OTA1"
}
