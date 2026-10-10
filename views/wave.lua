-- Input: data.waveform is a one-dimensional array of normalized PCM samples.
return {
  api_version = 1,
  bar_count = 0,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    local samples = ctx.data.waveform or {}
    local count = #samples
    if count == 0 then
      return
    end

    -- Touching columns form a continuous filled waveform silhouette instead
    -- of the separated frequency bars used by bars.lua.
    local sample_width = width / count
    local center = height * 0.5
    local color = ctx.theme.colors.primary
    local peak = 0
    for _, sample in ipairs(samples) do
      peak = math.max(peak, math.abs(sample))
    end
    if peak < 0.005 then
      -- Silence is still a waveform state; keep it obvious at a glance.
      canvas.rect(0, center - 2, width, 4, color, 2)
      return
    end

    canvas.rect(0, center - 0.5, width, 1, color, 0)
    for index, sample in ipairs(samples) do
      local amplitude = math.max(-1, math.min(1, sample))
      local sample_height = math.max(2, math.abs(amplitude) * height * 0.92)
      local y = amplitude >= 0 and center - sample_height or center
      canvas.rect((index - 1) * sample_width, y, sample_width + 0.25,
                  sample_height, color, 0)
    end
  end,
}
