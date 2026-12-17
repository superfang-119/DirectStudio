// Copyright (c) 2026 方知微 (Fang Zhiwei) — DirectStudio
// Author: 方知微 (@superfang119) | GPL-3.0-or-later OR Commercial

import React, { useEffect, useMemo, useState } from 'react'
import type { ByoaAgentInfo, ByoaStreamEvent } from '@shared/studioTypes'

interface ByoaDirectorDrawerProps {
  open: boolean
  projectSummary: string
  onClose: () => void
  onRefreshWorkspace: () => Promise<void>
  onNotify: (msg: string, err?: boolean) => void
}

const QUICK_PROMPTS = [
  {
    label: '9:16 悬疑短剧一键执导',
    prompt:
      '调用 build_drama_workflow 创建一个 9:16 都市悬疑 3 镜短剧（包含主角定妆卡、暴雨天台场景卡与3句台词），生成角色与场景参考图，调用 synthesize_voiceover 合成本地配音并 apply_lip_sync 渲染分镜，用 inspect_asset_frame(includeImage=true) 检查画面，最后生成字幕并 export_rough_cut(burnSubtitles=true)。'
  },
  {
    label: '全剧本地配音 + 口型对齐',
    prompt:
      '读取 directstudio://project/current/canvas 检查所有分镜 dialogue 台词，逐镜调用 synthesize_voiceover(engine="auto") 合成 48kHz 音频并用 apply_lip_sync 对齐帧网格与唇形渲染，最后 manage_subtitles(action="auto_from_shots") 更新字幕轨。'
  },
  {
    label: '多模态读帧 QA + 字幕成片',
    prompt:
      '调用 get_shot_contact_sheet(mode="continuity_strip", includeImage=true) 检查全片连戏，对关键镜头调用 inspect_asset_frame(includeImage=true) 核验构图，再执行 manage_subtitles(action="export_srt") 与 export_rough_cut(burnSubtitles=true, embedSubtitles=true) 并跑 verify_media_qa。'
  }
]

export const ByoaDirectorDrawer: React.FC<ByoaDirectorDrawerProps> = ({
  open,
  projectSummary,
  onClose,
  onRefreshWorkspace,
  onNotify
}) => {
  const [agents, setAgents] = useState<ByoaAgentInfo[]>([])
  const [selectedAgentId, setSelectedAgentId] = useState('codex')
  const [selectedModel, setSelectedModel] = useState('gpt-6.3-astra')
  const [prompt, setPrompt] = useState(QUICK_PROMPTS[0].prompt)
  const [running, setRunning] = useState(false)
  const [events, setEvents] = useState<ByoaStreamEvent[]>([])

  const refreshAgents = async () => {
    const list = await window.directStudio.discoverByoaAgents()
    setAgents(list)
    const firstInstalled = list.find((a) => a.installed) || list[0]
    if (firstInstalled) {
      setSelectedAgentId((prev) => (list.some((x) => x.id === prev && x.installed) ? prev : firstInstalled.id))
    }
  }

  useEffect(() => {
    if (open) {
      void refreshAgents()
    }
  }, [open])

  const activeAgent = useMemo(
    () => agents.find((a) => a.id === selectedAgentId) || agents[0] || null,
    [agents, selectedAgentId]
  )

  useEffect(() => {
    if (activeAgent && activeAgent.defaultModels.length > 0) {
      setSelectedModel(activeAgent.defaultModels[0])
    }
  }, [activeAgent?.id])

  useEffect(() => {
    const off = window.directStudio.onByoaEvent((evt) => {
      setEvents((prev) => [...prev.slice(-140), evt])
      if (evt.type === 'tool') {
        void onRefreshWorkspace()
      } else if (evt.type === 'done' || evt.type === 'error') {
        setRunning(false)
        void onRefreshWorkspace()
      }
    })
    return off
  }, [onRefreshWorkspace])

  if (!open) return null

  return (
    <aside className="byoa-drawer" data-testid="drawer-byoa">
      <div className="panel-header">
        <span className="panel-title">🤖 原生 BYOA 编程 Agent 导演台</span>
        <div style={{ display: 'flex', gap: 6 }}>
          <button className="btn btn-xs" onClick={() => void refreshAgents()}>刷新探测</button>
          <button className="btn btn-xs" data-testid="btn-close-byoa" onClick={onClose}>关闭</button>
        </div>
      </div>

      <div className="byoa-drawer-body">
        <div className="byoa-section">
          <div style={{ fontSize: 11, fontWeight: 700, marginBottom: 6 }}>
            已探测本地 Agent（{agents.filter((a) => a.installed).length}/{agents.length} 就绪 · 44 Headless MCP）
          </div>
          <div className="byoa-agent-list">
            {agents.map((a) => (
              <div
                key={a.id}
                data-testid={`byoa-agent-${a.id}`}
                className={`byoa-agent-item ${selectedAgentId === a.id ? 'active' : ''}`}
                onClick={() => setSelectedAgentId(a.id)}
              >
                <div style={{ minWidth: 0 }}>
                  <div style={{ fontSize: 11.5, fontWeight: 700, display: 'flex', alignItems: 'center', gap: 6 }}>
                    <span className={`dot ${a.installed ? '' : 'warn'}`} />
                    <span>{a.label}</span>
                  </div>
                  <div style={{ fontSize: 10, color: 'var(--text-2)', marginTop: 2 }}>
                    {a.installed ? a.resolvedPath : '未在 PATH 检测到 CLI（可走 HTTP MCP）'}
                  </div>
                </div>
                <button
                  className="btn btn-xs"
                  onClick={async (e) => {
                    e.stopPropagation()
                    const res = await window.directStudio.setupAgentHost(a.id, 'http', true)
                    if (res.ok) {
                      onNotify(`已为 ${res.label} 写入 HTTP MCP 与导演 Skill`)
                      await refreshAgents()
                    } else {
                      onNotify(res.error || `写入 ${a.label} 失败`, true)
                    }
                  }}
                >
                  {a.mcpConfigured ? '已配 MCP' : '接入+Skill'}
                </button>
              </div>
            ))}
          </div>
        </div>

        <div className="byoa-section">
          <div className="grid-2">
            <div className="field">
              <label className="field-label">导演 Agent</label>
              <select
                className="select"
                data-testid="byoa-select-agent"
                value={selectedAgentId}
                onChange={(e) => setSelectedAgentId(e.target.value)}
              >
                {agents.map((a) => (
                  <option key={a.id} value={a.id}>
                    {a.label} {a.installed ? '✓' : '(未检出)'}
                  </option>
                ))}
              </select>
            </div>
            <div className="field">
              <label className="field-label">模型</label>
              <select
                className="select"
                data-testid="byoa-select-model"
                value={selectedModel}
                onChange={(e) => setSelectedModel(e.target.value)}
              >
                {(activeAgent?.defaultModels || ['default']).map((m) => (
                  <option key={m} value={m}>{m}</option>
                ))}
              </select>
            </div>
          </div>

          <div style={{ display: 'flex', flexWrap: 'wrap', gap: 5, marginBottom: 8 }}>
            {QUICK_PROMPTS.map((qp) => (
              <button
                key={qp.label}
                className="btn btn-xs"
                onClick={() => setPrompt(qp.prompt)}
              >
                {qp.label}
              </button>
            ))}
          </div>

          <div className="field">
            <label className="field-label">导演指令（DirectStudio 44 工具实时联动执行）</label>
            <textarea
              className="textarea"
              style={{ minHeight: 92 }}
              value={prompt}
              onChange={(e) => setPrompt(e.target.value)}
            />
          </div>

          <div style={{ display: 'flex', gap: 8 }}>
            <button
              className="btn btn-accent"
              data-testid="btn-byoa-run"
              style={{ flex: 1 }}
              disabled={running || !prompt.trim()}
              onClick={async () => {
                setEvents([])
                setRunning(true)
                const res = await window.directStudio.runByoaTurn({
                  agentId: selectedAgentId,
                  model: selectedModel,
                  prompt,
                  projectSummary
                })
                if (!res.ok) {
                  setRunning(false)
                  onNotify(res.error || '启动 Agent 失败', true)
                }
              }}
            >
              {running ? '⏳ Agent 正在执导中...' : '▶ 启动 Agent 执导'}
            </button>
            {running && (
              <button
                className="btn"
                data-testid="btn-byoa-stop"
                onClick={async () => {
                  await window.directStudio.cancelByoaTurn()
                  setRunning(false)
                  onNotify('已终止当前 BYOA 回合')
                }}
              >
                ⏹ 停止
              </button>
            )}
          </div>
        </div>

        <div className="byoa-section" style={{ flex: 1, minHeight: 160, display: 'flex', flexDirection: 'column' }}>
          <div style={{ fontSize: 11, fontWeight: 700, marginBottom: 6 }}>实时执行流 ({events.length})</div>
          <div className="byoa-log-box">
            {events.length === 0 ? (
              <span style={{ color: 'var(--text-2)' }}>等待指令。支持 GPT-6.3 Astra 读帧、Codex、Claude Code、DeepSeek DSH、Antigravity 等本地直接驱动画布。</span>
            ) : (
              events.map((ev, i) => (
                <div key={i} className={`byoa-log-line ${ev.type}`}>
                  <span style={{ opacity: 0.65 }}>[{ev.type}]</span> {ev.text}
                </div>
              ))
            )}
          </div>
        </div>
      </div>
    </aside>
  )
}
