// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

export type DirectorPresetCategory = 'character' | 'style' | 'palette' | 'composition' | 'rhythm' | 'camera'

export interface DirectorPresetCard {
  id: string
  category: DirectorPresetCategory
  name: string
  description: string
  promptSnippet: string
  tags: string[]
  swatchColors?: string[]
}

export const DIRECTOR_PRESET_TABS: Array<{ id: DirectorPresetCategory; label: string }> = [
  { id: 'character', label: '角色' },
  { id: 'style', label: '风格' },
  { id: 'palette', label: '配色' },
  { id: 'composition', label: '构图' },
  { id: 'rhythm', label: '节奏' },
  { id: 'camera', label: '相机' }
]

export const DIRECTOR_PRESET_CARDS: DirectorPresetCard[] = [
  // 1. 角色 (Character)
  {
    id: 'char-detective-coat',
    category: 'character',
    name: '都市风衣男主',
    description: '深炭灰风衣+冷峻轮廓+干练短发，适合悬疑/商战短剧男主。',
    promptSnippet: 'East Asian man in his late 20s, tailored charcoal coat over crisp knit collar, clean matte skin texture, calm focused gaze',
    tags: ['短剧男主', '写实']
  },
  {
    id: 'char-sunlit-creator',
    category: 'character',
    name: '日光活力创作者',
    description: '浅米针织+亲和神态+自然肤质，适合口播/UGC 带货主角。',
    promptSnippet: 'Cheerful young East Asian creator wearing light beige linen overshirt, natural matte complexion, relaxed genuine smile',
    tags: ['口播', 'UGC']
  },
  {
    id: 'char-guofeng-swordsman',
    category: 'character',
    name: '国风高束发侠客',
    description: '玄墨刺绣唐装武服+青铜剑格，国风漫剧/武侠短剧主力角色。',
    promptSnippet: 'East Asian martial hero in dark indigo embroidered robe with subtle bronze shoulder guard, tied high hair bun, steady composed gaze',
    tags: ['国风', '武侠']
  },
  {
    id: 'char-vocalist-stage',
    category: 'character',
    name: '舞台主唱特写卡',
    description: '莫兰迪质感演出服+手握手持复古麦克风，适合 MV 主前景。',
    promptSnippet: 'Lead vocalist in muted slate jacket holding brushed chrome handheld microphone in foreground, subtle hair movement',
    tags: ['MV主唱', '舞台']
  },

  // 2. 风格 (Style)
  {
    id: 'style-clean-cinema',
    category: 'style',
    name: '清透院线 35mm',
    description: '自然日光+柔和暗部+微细胶片颗粒，避免死黑塑料味。',
    promptSnippet: '35mm cinema still, soft diffused natural daylight at 5600K, gentle shadow transition, fine organic film grain, matte skin tone',
    tags: ['清透院线', '自然光']
  },
  {
    id: 'style-donghua-ink',
    category: 'style',
    name: '工笔国风动画',
    description: '锐利墨线+细腻厚涂层次+通透天光，适合 16:9 漫剧。',
    promptSnippet: 'high-craft Chinese animated film style, crisp brush ink contours, delicate painterly shading, clear luminous daylight sky',
    tags: ['漫剧', '国风']
  },
  {
    id: 'style-stage-followspot',
    category: 'style',
    name: '5000K 莫兰迪舞台',
    description: '低饱和灰蓝舞台配独立 5000K 顶追光，确保人像肤色通透稳定。',
    promptSnippet: 'concert stage lit by clean 5000K top followspot over muted Morandi slate backdrop, soft atmospheric haze, crisp subject edge',
    tags: ['MV', '舞台追光']
  },
  {
    id: 'style-tabletop-commercial',
    category: 'style',
    name: '棚拍商业广告',
    description: '大柔光箱+干净木石桌面+精密产品高光，适合产品 TVC。',
    promptSnippet: 'clean commercial studio softbox lighting, subtle architectural shadows on warm oak surface, razor-sharp material finish',
    tags: ['TVC', '产品静物']
  },

  // 3. 配色 (Palette)
  {
    id: 'palette-warm-morning',
    category: 'palette',
    name: '晨光暖米与浅木',
    description: '5500K 晨间自然暖金配柔和奶油白与浅木色。',
    promptSnippet: 'warm morning ivory, sunlit pale oak, and muted sage green color palette with balanced highlight roll-off',
    tags: ['日光', '清透'],
    swatchColors: ['#f4efe6', '#d8b98a', '#97a796', '#3c4347']
  },
  {
    id: 'palette-morandi-slate',
    category: 'palette',
    name: '莫兰迪灰蓝石青',
    description: '克制低饱和雾蓝灰与浅金高光点缀，耐看不溢出。',
    promptSnippet: 'muted Morandi slate blue, cool silver mist, and gentle warm gold accent highlights, restrained cinema saturation',
    tags: ['舞台', '高级灰'],
    swatchColors: ['#222c38', '#4f6272', '#b7c4cf', '#d7b377']
  },
  {
    id: 'palette-ink-vermilion',
    category: 'palette',
    name: '墨青与朱砂金',
    description: '国风青墨石墙衬克制朱砂与古铜金，沉稳大气。',
    promptSnippet: 'deep indigo ink, weathered stone gray, and restrained vermilion and antique bronze accents',
    tags: ['国风', '史诗'],
    swatchColors: ['#1b2330', '#4d5d6b', '#a83c32', '#c99b52']
  },
  {
    id: 'palette-nordic-daylight',
    category: 'palette',
    name: '北欧清冷天光',
    description: '通透自然白光与天青玻璃反射，适合都市效率短剧。',
    promptSnippet: 'crisp overcast daylight, sky-blue window reflections, clean off-white plaster, and soft slate shadows',
    tags: ['都市', '冷色调'],
    swatchColors: ['#eef3f7', '#89a7bd', '#47596b', '#1c232b']
  },

  // 4. 构图 (Composition)
  {
    id: 'comp-foreground-mcu',
    category: 'composition',
    name: '前景近景压中心',
    description: '主角贴近前景 MCU 锁死颜控中心，配角退至中后景深互动。',
    promptSnippet: 'lead subject framed in foreground medium close-up anchoring visual center while supporting figures interact softly in blurred background depth',
    tags: ['防游客照', '纵深']
  },
  {
    id: 'comp-vertical-rule-thirds',
    category: 'composition',
    name: '竖屏 9:16 上留白三分法',
    description: '人物眼睛落在上三分线附近，为底部字幕留出干净空间。',
    promptSnippet: 'vertical 9:16 rule-of-thirds composition, eyes positioned cleanly near upper third line leaving open lower margin for subtitles',
    tags: ['竖屏短剧', '避字幕']
  },
  {
    id: 'comp-ots-dialogue',
    category: 'composition',
    name: '过肩正反打对峙',
    description: '虚化前景肩部轮廓引出对手方正脸，强连戏调度构图。',
    promptSnippet: 'over-the-shoulder reverse framing with softly defocused foreground shoulder framing opponent across shallow depth of field',
    tags: ['对白', '连戏']
  },
  {
    id: 'comp-wide-architecture',
    category: 'composition',
    name: '广角对称环境定场',
    description: '建筑纵深引导线+明确空间门窗锚点，稳固后续切镜走位。',
    promptSnippet: 'wide architectural establishing framing with clear leading lines, balanced doorway and window landmarks across the set',
    tags: ['空镜定场', '空间锁']
  },

  // 5. 节奏 (Rhythm)
  {
    id: 'rhythm-hook-2s',
    category: 'rhythm',
    name: '2秒强开篇一动到底',
    description: '单一清晰物理动作贯穿到底，克服 H3 短镜静态重力井。',
    promptSnippet: 'immediate decisive gesture starting from frame one with continuous natural body weight shift and clean follow-through motion',
    tags: ['2s快切', '防静止']
  },
  {
    id: 'rhythm-eye-then-speak',
    category: 'rhythm',
    name: '先眼后嘴微反应拍',
    description: '瞳孔先转、轻吸一口气随后轻微动作，拒绝机械木偶摆拍。',
    promptSnippet: 'eyes flick quickly toward the target first, slight calm breath lifts shoulders before speaking naturally with understated hand gesture',
    tags: ['真表演', '微表情']
  },
  {
    id: 'rhythm-wind-cloth-ambient',
    category: 'rhythm',
    name: '空气感衣角与光影流动',
    description: '发丝/衣襟微拂配合现场干净空气声，营造活人呼吸感。',
    promptSnippet: 'gentle breeze lifting loose hair strands and fabric edge smoothly across frame, quiet natural room ambience',
    tags: ['呼吸感', '空镜']
  },
  {
    id: 'rhythm-continuous-action-end',
    category: 'rhythm',
    name: '切镜前收尾留势',
    description: '动作自然延伸到镜尾而不骤停，便于无缝衔接下一镜。',
    promptSnippet: 'fluid continuous movement carrying momentum cleanly into the final second without abrupt pause',
    tags: ['连戏', 'action']
  },

  // 6. 相机 (Camera)
  {
    id: 'cam-dolly-in-35',
    category: 'camera',
    name: '35mm 稳轨缓推近',
    description: '情绪升温或揭晓线索时的电影级稳轨缓推。',
    promptSnippet: 'smooth slow dolly-in on 35mm cinema lens toward subject with natural edge perspective parallax',
    tags: ['推镜', '35mm']
  },
  {
    id: 'cam-handheld-50',
    category: 'camera',
    name: '50mm 微呼吸手持跟拍',
    description: '轻微真实呼吸感手持跟随，兼具记录真实感与画面稳定。',
    promptSnippet: 'natural breathing handheld 50mm lens tracking subtly with subject movement, crisp sharp focus on eyes',
    tags: ['手持', '50mm']
  },
  {
    id: 'cam-orbit-stage',
    category: 'camera',
    name: '稳定器环绕横移',
    description: '适合舞台 MV、武器亮招或产品 Hero 的流畅环绕运镜。',
    promptSnippet: 'fluid Steadicam lateral arc orbiting smoothly around subject, maintaining foreground-to-background depth separation',
    tags: ['环绕', 'MV/产品']
  },
  {
    id: 'cam-macro-rack-focus',
    category: 'camera',
    name: '85mm 浅景深移焦',
    description: '前景微虚转向关键信物/眼神锐利对焦，制造戏剧注意力。',
    promptSnippet: '85mm shallow depth-of-field rack focus shifting cleanly from foreground edge onto crisp sharp main subject',
    tags: ['移焦', '85mm特写']
  }
]

/** Appends a preset prompt snippet idempotently without duplicating existing text. */
export function appendPresetSnippet(currentPrompt: string, snippet: string): string {
  const cleanSnippet = snippet.trim().replace(/[.,;]+$/, '')
  if (!cleanSnippet) return currentPrompt
  const trimmed = currentPrompt.trim()
  if (!trimmed) return cleanSnippet + '.'
  if (trimmed.toLowerCase().includes(cleanSnippet.toLowerCase())) return currentPrompt
  const sep = /[.!?。！？]$/.test(trimmed) ? ' ' : ', '
  return `${trimmed}${sep}${cleanSnippet}.`
}
