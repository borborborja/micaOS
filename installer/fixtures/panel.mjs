// On a phone the simulator and the AP are stacked. Bring the AP frame
// back into the parent viewport after a confirmation on the virtual watch.
export async function panelTab(page,tab){
  await page.locator("#preview").scrollIntoViewIfNeeded();
  await page.frameLocator("#preview").locator("#pkNav [data-tab="+tab+"]").click();
}
