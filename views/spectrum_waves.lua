-- Draw a small bundle of traces from normalized PCM waveform samples.
-- The traces share the same center baseline and follow the same signal so
-- they read as one layered shape instead of separate oscillators.
return {
  api_version = 1,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    local samples = ctx.data.waveform or {}
    local sample_count = #samples
    local wave_count = math.max(1, math.min(4,
        math.floor((ctx.data.wave_count or 3) + 0.5)))
    if width <= 0 or height <= 0 or sample_count < 2 then
      return
    end

    local center = height * 0.5
    local peak = 0
    for _, sample in ipairs(samples) do
      peak = math.max(peak, math.abs(sample))
    end
    local base = ctx.theme.colors.accent
    if peak < 0.005 then
      canvas.rect(0, center - 2, width, 4, base, 2)
      return
    end

    -- Curves expand into many line commands, especially for high-frequency
    -- PCM. Keep a fixed total point budget across the bundle so changing the
    -- trace count cannot suddenly multiply curve tessellation work.
    local points_per_trace = math.max(12, math.floor(48 / wave_count))
    local point_count = math.min(sample_count, points_per_trace)
    local thickness = math.max(6.0, height * 0.04)
    for wave = wave_count, 1, -1 do
      local alpha = 0.38 + (wave / wave_count) * 0.5
      local color = {base[1], base[2], base[3], base[4] * alpha}
      local scale = 0.84 + (wave / wave_count) * 0.16
      local function point(index)
        local bounded = math.max(1, math.min(point_count, index))
        local progress = (bounded - 1) / (point_count - 1)
        local sample_index = math.floor(progress * (sample_count - 1)) + 1
        local amplitude = math.max(-1, math.min(1, samples[sample_index] or 0))
        return progress * width, center - amplitude * height * 0.42 * scale
      end

      for index = 1, point_count - 1 do
        local x0, y0 = point(index - 1)
        local x1, y1 = point(index)
        local x2, y2 = point(index + 1)
        local x3, y3 = point(index + 2)
        local tension = 1 / 6
        canvas.curve(x1, y1,
            x1 + (x2 - x0) * tension, y1 + (y2 - y0) * tension,
            x2 - (x3 - x1) * tension, y2 - (y3 - y1) * tension,
            x2, y2, color, thickness)
      end
    end
  end,
}
