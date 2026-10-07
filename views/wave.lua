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

    local gap = math.max(1, width * 0.003)
    local sample_width = math.max(1, (width - gap * (count - 1)) / count)
    local center = height * 0.5
    local color = ctx.theme.colors.accent
    for index, sample in ipairs(samples) do
      local amplitude = math.max(-1, math.min(1, sample))
      local sample_height = math.max(2, math.abs(amplitude) * height * 0.9)
      local y = amplitude >= 0 and center - sample_height or center
      local x = (index - 1) * (sample_width + gap)
      canvas.rect(x, y, sample_width, sample_height, color,
                  math.min(sample_width * 0.5, 3))
    end
  end,
}
