import {chromium} from "playwright-core";
import {fileURLToPath} from "node:url";
const browser=await chromium.launch({executablePath:process.env.CHROME_BIN||undefined});
try{
  const path=new URL("../build/Installa-micaOS.html",import.meta.url);
  for(const [w,h] of [[1440,940],[1280,788],[820,1180],[390,844],[320,720]]){
    const page=await browser.newPage({viewport:{width:w,height:h}});
    page.on("pageerror",error=>console.error(error));
    page.on("console",log=>{if(log.type()==="error")console.error(log.text());});
    await page.goto(path.href);
    console.log(w,await page.locator("#status").textContent());
    for(const id of ["install-panel","config","help"]){
      if(id!=="install-panel")await page.locator('nav a[href="#'+id+'"]').click();
      await page.locator("#"+id).waitFor({state:"visible"});
      await page.evaluate(()=>scrollTo(0,0));
      if(await page.evaluate(()=>document.documentElement.scrollWidth>innerWidth))throw new Error(w+"px overflow "+id);
      await page.screenshot({path:fileURLToPath(new URL("../build/previews/usb-"+id+"-"+w+".png",import.meta.url)),fullPage:true});
    }
    await page.close();
  }
}finally{await browser.close()}
