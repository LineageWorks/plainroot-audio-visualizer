-- Input: data.waveform is a one-dimensional array of normalized PCM samples.
return {
  api_version = 1,
  bar_count = 0,
  render = function(ctx, canvas)
    local width = math.max(0, ctx.area.width or 0)
    local height = math.max(0, ctx.area.height or 0)
    local samples = ctx.data.waveform or {}
    local sample_count = #samples
    if width <= 0 or height <= 0 or sample_count == 0 then
      return
    end

    -- Use one column per couple of horizontal pixels. Pooling each bucket
    -- keeps waveform detail without drawing subpixel columns on small screens.
    local count = math.min(sample_count, math.max(1, math.floor(width / 2)))
    local sample_width = width / count
    local center = height * 0.5
    local color = ctx.theme.colors.primary
    local peak = 0
    for _, sample in ipairs(samples) do
      peak = math.max(peak, math.abs(sample))
    end
    if peak < 0.005 then
      local baseline = math.min(3, math.max(1, math.min(width, height) * 0.012))
      canvas.rect(0, center - baseline * 0.5, width, baseline, color,
                  baseline * 0.5)
      return
    end

    local baseline = math.min(2, math.max(1, math.min(width, height) * 0.008))
    canvas.rect(0, center - baseline * 0.5, width, baseline, color, 0)
    for index = 1, count do
      local first = math.floor((index - 1) * sample_count / count) + 1
      local last = math.max(first, math.floor(index * sample_count / count))
      local positive = 0
      local negative = 0
      for sample_index = first, last do
        local amplitude = math.max(-1, math.min(1, samples[sample_index] or 0))
        positive = math.max(positive, amplitude)
        negative = math.min(negative, amplitude)
      end

      local x = (index - 1) * sample_width
      local positive_height = positive * height * 0.46
      local negative_height = -negative * height * 0.46
      if positive_height > 0 then
        canvas.rect(x, center - positive_height, sample_width + 0.25,
                    positive_height, color, 0)
      end
      if negative_height > 0 then
        canvas.rect(x, center, sample_width + 0.25, negative_height, color, 0)
      end
    end
  end,
}
