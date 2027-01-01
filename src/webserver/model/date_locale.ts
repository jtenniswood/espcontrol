import { DATE_LOCALES } from "../generated/date_locales";
import { normalizeLanguage } from "./settings";

export function dateLocale(language: unknown) {
    const code = normalizeLanguage(language);
    return Object.prototype.hasOwnProperty.call(DATE_LOCALES, code)
        ? DATE_LOCALES[code as keyof typeof DATE_LOCALES] : DATE_LOCALES.en;
}

// The input parts use the panel timezone and Gregorian numeric dates.
export function clockDateValues(parts: Intl.DateTimeFormatPart[], language: unknown) {
    const value = (type: string) => parts.find(part => part.type === type)?.value;
    const day = value("day"), month = value("month"), year = value("year");
    if (!day || !month || !year) return undefined;
    const locale = dateLocale(language);
    const weekday = new Date(Date.UTC(Number(year), Number(month) - 1, Number(day))).getUTCDay();
    return { day: day + locale.suffix, month: locale.months[Number(month) - 1], year, weekday: locale.weekdays[weekday] };
}
