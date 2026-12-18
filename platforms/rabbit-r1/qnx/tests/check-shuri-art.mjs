// Rebuild only the static artwork from the user's Shuri kit. Browser content
// and chrome are never loaded. This script is a development tool, not a
// runtime dependency. Requires Chrome and pngquant, both on the build host.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {createHash} from 'node:crypto';
import {mkdtempSync, readFileSync, writeFileSync, rmSync} from 'node:fs';
import {join, resolve} from 'node:path';
import {tmpdir} from 'node:os';
import {inflateSync} from 'node:zlib';
import {fileURLToPath, pathToFileURL} from 'node:url';

const profiles = [
    // Target width, height, sun center and radius, near tree line, suffix.
    [480,640,222,47,344,''],
    [480,564,178,38,270,'-compact'],
    [564,480,127,23,190,'-wide'],
    [640,480,127,23,190,'-rotated'],
];

const output = fileURLToPath(new URL('../src/devices/qnx/browser/art/', import.meta.url));
// A normal test run uses only Node and the packaged files. Re-render only
// when explicitly given the source kit path.
if (!process.argv[2]) {
    verify();
    process.exit(0);
}
const kit = resolve(process.argv[2]);
const source = readFileSync(join(kit, 'Landscape-reference.js'), 'utf8');
assert.equal(createHash('sha256').update(source).digest('hex'),
    '78d2dd22e612cd34482ef53755a249f04769328f2ff060f927bcfe78fa289de2');
// Keep the paper grain in the sky. At R1 density full-strength noise
// consumes much of the boot budget, especially in the dark lower third.
// Draw narrow foreground waves and birds directly on the output grid. This
// avoids undersampling the curves when the mountain band gets shorter.
const drawing = source
    .replace('(rand()-.5)*15', '(rand()-.5)*(i>W*4*1360 ? 2 : 7)')
    .replace(/^\[\[213,652,18.*$/m, '')
    .replace(/^for\(let i=0;i<42;.*$/m, '');
const html = readFileSync(join(kit, 'reference.html'), 'utf8');
const badges = Object.fromEntries(['youtube','figma','mobbin'].map(name => {
    const start = html.indexOf("'" + name + ".com':'<svg");
    assert.ok(start > 0);
    const svg = html.slice(html.indexOf('<svg', start), html.indexOf('</svg>', start) + 6)
        .replace('<svg ', '<svg xmlns="http://www.w3.org/2000/svg" width="96" height="96" ');
    return [name, 'data:image/svg+xml;base64,' + Buffer.from(svg).toString('base64')];
}));
async function render(profiles, badges) {
    const pngs = {};
    const canvas = document.createElement('canvas');
    const context = canvas.getContext('2d');
    const bg = document.getElementById('wave');
    for (const [w,h,center,radius,trees,suffix] of profiles) {
        // The original generator counter-scales the sun's horizontal axis.
        // Give it the actual vertical scale of the celestial band. The hills
        // and foreground use their own cuts to keep the clock and tiles clear.
        bg.style.width = w + 'px';
        bg.style.height = Math.round(1800 * radius / 119) + 'px';
        for (const night of [false,true]) {
            dark = night;
            draw();
            canvas.width = w;
            canvas.height = h;
            context.imageSmoothingQuality = 'high';
            const bands = [[0,0],[591,center-radius],[829,center+radius],
                [1180,trees],[1360,trees+55],[1800,h]];
            for (let i=1; i<bands.length; ++i) {
                const [sy,dy] = bands[i-1];
                context.drawImage(bg,0,sy,860,bands[i][0]-sy,0,dy,w,bands[i][1]-dy);
            }
            const yOnScreen = y => {
                const i = bands.findIndex(([sy]) => sy>=y);
                const [a,b] = bands[i-1], [c,d] = bands[i];
                return b+(y-a)*(d-b)/(c-a);
            };
            const scale = w / 860;
            context.strokeStyle = night ? '#e9ded0' : '#374744';
            context.lineWidth = 1.2;
            for (const [x,y,span] of [[213,652,18],[255,623,14],[293,657,11],[180,684,9],[317,609,8]]) {
                const cx = scale*x, cy = yOnScreen(y), r = scale*span;
                context.beginPath();
                context.moveTo(cx-r,cy-r*.35);
                context.quadraticCurveTo(cx-r*.25,cy-r*.4,cx,cy+r*.18);
                context.quadraticCurveTo(cx+r*.3,cy-r*.5,cx+r,cy-r*.48);
                context.stroke();
            }
            // Project the original cubic curve one point at a time because
            // the y scale changes at the near tree line.
            for (let i=0;i<42;i++) {
                context.beginPath();
                for (let j=0;j<=200;j++) {
                    const t=j/200, k=1-t;
                    const x=-10*k*k*k + 3*390*k*k*t + 3*595*k*t*t + 875*t*t*t;
                    const y=(1160+i*4)*k*k*k + 3*(1010+i*7)*k*k*t + 3*(1320+i*2)*k*t*t + (900+i*11)*t*t*t;
                    context.lineTo(x*scale,yOnScreen(y));
                }
                context.strokeStyle='rgba(96,247,223,'+((night ? .48 : .33)*Math.exp(-i/19))+')';
                context.lineWidth = i ? .43 : 1.1;
                context.stroke();
            }
            pngs[(night ? 'night' : 'day')+suffix] = canvas.toDataURL();
        }
    }
    canvas.width = canvas.height = 96;
    // The reference uses a clipped four-color conic gradient on a bold G.
    const gradient = context.createConicGradient(-130 * Math.PI / 180,48,48);
    for (const [start,end,color] of [[0,.34,'#4285f4'],[.34,.56,'#34a853'],
            [.56,.73,'#fbbc05'],[.73,1,'#ea4335']]) {
        gradient.addColorStop(start,color);
        gradient.addColorStop(end,color);
    }
    context.fillStyle = gradient;
    context.textAlign = 'center';
    context.font = 'bold 90px Arial, sans-serif';
    context.fillText('G',48,80);
    pngs.google = canvas.toDataURL();
    for (const [name,url] of Object.entries(badges)) {
        const image = new Image();
        image.src = url;
        await image.decode();
        context.clearRect(0,0,96,96);
        context.drawImage(image,0,0,96,96);
        pngs[name] = canvas.toDataURL();
    }
    document.body.textContent=JSON.stringify(pngs);
}

const temp = mkdtempSync(join(tmpdir(),'shuri-art-'));
try {
    const driver = join(temp,'draw.html');
    writeFileSync(driver, '<!doctype html><body><canvas id="wave"></canvas><script>\n' +
        drawing + '\n(' + render.toString() + ')(' + JSON.stringify(profiles) + ',' +
        JSON.stringify(badges) + ').catch(e=>document.body.textContent=e.stack);</script>');
    const doc = execFileSync(process.env.CHROME_BIN ||
        '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
        ['--headless','--no-first-run','--disable-background-networking','--disable-extensions',
         '--disable-gpu','--user-data-dir='+join(temp,'profile'),'--virtual-time-budget=5000',
         '--dump-dom',pathToFileURL(driver).href],
        {encoding:'utf8',maxBuffer:24*1024*1024,timeout:45000,stdio:['ignore','pipe','ignore']});
    const files = JSON.parse(doc.split('<body>')[1].split('</body>')[0]);
    assert.equal(Object.keys(files).length,profiles.length*2+4);
    let total = 0;
    for (const [name,url] of Object.entries(files)) {
        assert.match(name,/^(?:day|night)(?:-compact|-wide|-rotated)?$|^(?:google|youtube|figma|mobbin)$/);
        const data=Buffer.from(url.split(',')[1],'base64');
        const bytes = data.readUInt32BE(16)===96 ? data :
            execFileSync('pngquant',['--strip','--speed','2','--nofs','224','-'],{input:data});
        total+=bytes.length;
        writeFileSync(join(output,name+'.png'),bytes);
        console.log(name,bytes.readUInt32BE(16),bytes.readUInt32BE(20),bytes.length);
    }
    assert.ok(total < 1024*1024);
    console.log('PNG bytes',total);
} finally {
    rmSync(temp,{recursive:true,force:true});
}

verify();

function verify() {
    let total = 0;
    const asset = name => {
        const data=readFileSync(join(output,name));
        total+=data.length;
        return data;
    };
    // pngquant emits 8-bit, non-interlaced, unfiltered palette scanlines.
    for (const [w,h,center,radius,,suffix] of profiles) {
        for (const theme of ['day','night']) {
            const name = theme+suffix+'.png';
            const png=asset(name);
            assert.equal(png.readUInt32BE(16), w, name);
            assert.equal(png.readUInt32BE(20), h, name);
            assert.equal(png[24], 8);
            assert.equal(png[25], 3);
            const chunks=[];
            let colors;
            for (let i=8; i<png.length;) {
                const size=png.readUInt32BE(i);
                const tag=png.toString('ascii',i+4,i+8);
                if (tag==='PLTE') colors=png.subarray(i+8,i+8+size);
                if (tag==='IDAT') chunks.push(png.subarray(i+8,i+8+size));
                i+=size+12;
            }
            const rows=inflateSync(Buffer.concat(chunks));
            assert.equal(rows.length,h*(w+1));
            for (let y=0; y<h; ++y) assert.equal(rows[y*(w+1)],0);
            const color=(x,y) => {
                const index=rows[y*(w+1)+x+1]*3;
                return colors.subarray(index,index+3);
            };
            // Compare the visible upper semicircle to the reference at three
            // heights. The mountain layers occlude the lower portion.
            for (const fraction of [0,.5,.8]) {
                const dy=Math.round(fraction*radius);
                const width=2*Math.sqrt(radius*radius-dy*dy);
                const xs=[];
                for (let x=Math.floor(w/2); x<w; ++x) {
                    const [r,g,b]=color(x,center-dy);
                    if (theme==='day' ? r>205 && g<156 && b<130 : r>192 && g>180 && b>155) xs.push(x);
                }
                assert.ok(Math.abs(xs.at(-1)-xs[0]+1-width)<5,name+' disk shape');
                assert.ok(Math.abs((xs.at(-1)+xs[0])/2-w*575/860)<2,name+' disk position');
            }
            const [r,g,b] = color(w>>1,20);
            assert.ok(theme==='day' ? r>180 && g>180 && b>170 : r<50 && g<80 && b<120,name+' sky');
            const lower = color(w>>1,h-40);
            assert.ok(Math.max(...lower)<70 && lower[2]>lower[0],name+' foreground');
        }
    }
    for (const name of ['google','youtube','figma','mobbin']) {
        const icon=asset(name+'.png');
        assert.equal(icon.readUInt32BE(16),96);
        assert.equal(icon.readUInt32BE(20),96);
        assert.equal(icon[25],6);
    }
    assert.equal(asset('Clock.ttf').readUInt32BE(0),65536);
    assert.ok(asset('Clock-LICENSE.txt').includes('SIL OPEN FONT LICENSE'));
    assert.ok(total < 1024*1024);
    console.log('PASS 8 landscape variants, disk geometry, 4 transparent badges and clock font,',total,'bytes');
}
