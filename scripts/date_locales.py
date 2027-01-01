"""Compact month names for clock bars, without trailing abbreviation periods."""

ORDINAL_DAY_LANGUAGES = {"cs", "da", "de", "fi", "hu", "nb", "sk", "sl"}
SHORT_MONTHS = {
    "cs": "led úno bře dub kvě čvn čvc srp zář říj lis pro",
    "da": "jan feb mar apr maj jun jul aug sep okt nov dec",
    "de": "Jan Feb Mär Apr Mai Jun Jul Aug Sep Okt Nov Dez",
    "en": "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec",
    "es": "ene feb mar abr may jun jul ago sept oct nov dic",
    "fi": "tammi helmi maalis huhti touko kesä heinä elo syys loka marras joulu",
    "fr": "janv févr mars avr mai juin juil août sept oct nov déc",
    "he": "ינו׳ פבר׳ מרץ אפר׳ מאי יוני יולי אוג׳ ספט׳ אוק׳ נוב׳ דצמ׳",
    "hu": "jan febr márc ápr máj jún júl aug szept okt nov dec",
    "it": "gen feb mar apr mag giu lug ago set ott nov dic",
    "nb": "jan feb mar apr mai jun jul aug sep okt nov des",
    "nl": "jan feb mrt apr mei jun jul aug sep okt nov dec",
    "pl": "sty lut mar kwi maj cze lip sie wrz paź lis gru",
    "pt-br": "jan fev mar abr mai jun jul ago set out nov dez",
    "pt": "jan fev mar abr mai jun jul ago set out nov dez",
    "ro": "ian feb mar apr mai iun iul aug sept oct nov dec",
    "ru": "янв февр март апр май июнь июль авг сент окт нояб дек",
    "sk": "jan feb mar apr máj jún júl aug sep okt nov dec",
    "sl": "jan feb mar apr maj jun jul avg sep okt nov dec",
    "sv": "jan feb mars apr maj juni juli aug sep okt nov dec",
    "tr": "Oca Şub Mar Nis May Haz Tem Ağu Eyl Eki Kas Ara",
    "uk": "січ лют бер квіт трав черв лип серп вер жовт лист груд",
}


def date_locale(language, strings):
    months = SHORT_MONTHS.get(language, SHORT_MONTHS["en"]).split()
    if len(months) != 12:
        raise ValueError(f"Expected 12 short months for {language}")
    days = ("sun", "mon", "tues", "weds", "thurs", "fri", "sat")
    return {
        "suffix": "." if language in ORDINAL_DAY_LANGUAGES else "",
        "months": months,
        "weekdays": [strings[f"weekday_{day}"].rstrip(".") for day in days],
    }
