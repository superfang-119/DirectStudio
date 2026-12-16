// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useState } from 'react'
import {
  DIRECTOR_PRESET_CARDS,
  DIRECTOR_PRESET_TABS,
  type DirectorPresetCard,
  type DirectorPresetCategory
} from '@shared/directorPresets'

interface DirectorPresetDrawerProps {
  onApplySnippet: (snippet: string, card: DirectorPresetCard) => void
  defaultOpen?: boolean
  testIdPrefix?: string
}

export const DirectorPresetDrawer: React.FC<DirectorPresetDrawerProps> = ({
  onApplySnippet,
  defaultOpen = false,
  testIdPrefix = 'director-presets'
}) => {
  const [open, setOpen] = useState(defaultOpen)
  const [tab, setTab] = useState<DirectorPresetCategory>('character')
  const cards = DIRECTOR_PRESET_CARDS.filter((c) => c.category === tab)

  return (
    <div
      className="field"
      data-testid={`${testIdPrefix}-panel`}
      style={{
        border: '1px solid var(--border)',
        borderRadius: 6,
        padding: '6px 8px',
        background: 'rgba(255,255,255,0.02)'
      }}
    >
      <div
        style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', cursor: 'pointer' }}
        onClick={() => setOpen((v) => !v)}
        data-testid={`${testIdPrefix}-toggle`}
        role="button"
        tabIndex={0}
        onKeyDown={(e) => {
          if (e.key === 'Enter' || e.key === ' ') {
            e.preventDefault()
            setOpen((v) => !v)
          }
        }}
      >
        <span style={{ fontSize: 11, fontWeight: 700 }}>🎛 导演预设卡（6 维 H3 词库）</span>
        <span style={{ fontSize: 10, color: 'var(--text-2)' }}>{open ? '收起 ▲' : '展开速选 ▼'}</span>
      </div>

      {open && (
        <div style={{ marginTop: 8 }}>
          <div style={{ display: 'flex', flexWrap: 'wrap', gap: 4, marginBottom: 6 }}>
            {DIRECTOR_PRESET_TABS.map((t) => (
              <button
                key={t.id}
                type="button"
                data-testid={`${testIdPrefix}-tab-${t.id}`}
                className={`tab-chip ${tab === t.id ? 'active' : ''}`}
                style={{ fontSize: 10, padding: '2px 7px' }}
                onClick={() => setTab(t.id)}
              >
                {t.label}
              </button>
            ))}
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: '1fr 1fr', gap: 5 }}>
            {cards.map((c) => (
              <button
                key={c.id}
                type="button"
                data-testid={`${testIdPrefix}-card-${c.id}`}
                className="btn btn-xs"
                style={{
                  textAlign: 'left',
                  padding: '5px 7px',
                  display: 'flex',
                  flexDirection: 'column',
                  alignItems: 'flex-start',
                  gap: 3,
                  whiteSpace: 'normal',
                  lineHeight: 1.35
                }}
                onClick={() => onApplySnippet(c.promptSnippet, c)}
                title={c.promptSnippet}
              >
                <div style={{ display: 'flex', width: '100%', justifyContent: 'space-between', alignItems: 'center', gap: 4 }}>
                  <span style={{ fontWeight: 700, fontSize: 10 }}>{c.name}</span>
                  {c.swatchColors && c.swatchColors.length > 0 && (
                    <span style={{ display: 'inline-flex', gap: 2 }}>
                      {c.swatchColors.map((hex) => (
                        <span
                          key={hex}
                          style={{
                            width: 7,
                            height: 7,
                            borderRadius: 2,
                            background: hex,
                            border: '1px solid rgba(255,255,255,0.25)'
                          }}
                        />
                      ))}
                    </span>
                  )}
                </div>
                <span style={{ fontSize: 9.5, color: 'var(--text-2)' }}>{c.description}</span>
              </button>
            ))}
          </div>
        </div>
      )}
    </div>
  )
}
