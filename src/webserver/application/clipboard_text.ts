export async function copyText(document: Document, text: string): Promise<boolean> {
  try {
    const clipboard = document.defaultView?.navigator.clipboard;
    if (clipboard) {
      await clipboard.writeText(text);
      return true;
    }
  } catch {
    // A display served over local HTTP may require selection-based copying.
  }
  const previousFocus = document.activeElement as HTMLElement | null;
  const selection = document.createElement("textarea");
  selection.value = text;
  selection.readOnly = true;
  selection.style.cssText = "position:fixed;opacity:0;pointer-events:none";
  document.body.append(selection);
  try {
    selection.focus({ preventScroll: true });
    selection.select();
    return document.execCommand("copy");
  } catch {
    return false;
  } finally {
    selection.remove();
    previousFocus?.focus({ preventScroll: true });
  }
}
