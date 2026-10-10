-- Input: data.waveform is a one-dimensional array of normalized PCM samples.
-- Draw a rounded, smoothed PCM trace with the Lua canvas curve primitive.
return {
  api_version = 1,
  bar_count = 0,
  render = function(ctx, canvas)
    local width = ctx.area.width
    local height = ctx.area.height
    local samples = ctx.data.waveform or {}
    local sample_count = #samples
    if sample_count == 0 then
      return
    end
    -- The Lua canvas expands curves into rounded line commands. Keep the
    -- rendered point count bounded while sampling across the full PCM frame.
    local count = math.min(sample_count, 128)

    local center = height * 0.5
    local color = ctx.theme.colors.primary
    local peak = 0
    for _, sample in ipairs(samples) do
      peak = math.max(peak, math.abs(sample))
    end
    if peak < 0.005 then
      canvas.rect(0, center - 2, width, 4, color, 2)
      return
    end

    local thickness = math.max(2, height * 0.018)
    local function sample_y(sample)
      local amplitude = math.max(-1, math.min(1, sample))
      return center - amplitude * height * 0.44
    end

    if count == 1 then
      canvas.line(0, sample_y(samples[1]), width, sample_y(samples[1]),
                  color, thickness)
      return
    end

    local function point(index)
      local bounded = math.max(1, math.min(count, index))
      local progress = (bounded - 1) / (count - 1)
      local sample_index = math.floor(progress * (sample_count - 1)) + 1
      return progress * width, sample_y(samples[sample_index])
    end
    for index = 1, count - 1 do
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
  end,
}
