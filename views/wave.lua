-- Input: data.waveform is a one-dimensional array of normalized PCM samples.
return {
  api_version = 1,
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
    local color = ctx.theme.colors.accent
    canvas.rect(0, center - 1, width, 2,
                {color[1], color[2], color[3], color[4] * 0.35}, 1)
    for index, sample in ipairs(samples) do
      local amplitude = math.max(-1, math.min(1, sample))
      local sample_height = math.max(2, math.abs(amplitude) * height * 0.92)
      local y = amplitude >= 0 and center - sample_height or center
      canvas.rect((index - 1) * sample_width, y, sample_width + 0.25,
                  sample_height, color, 0)
    end
  end,
}
