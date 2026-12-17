# Simple owner webpage

[Original Arduino header](Day2Page.h) · [HTML, CSS and JavaScript](owner.html) · [Full-size example](request-7.png)

This first version let us check the request, approval and measurement flow before we designed the final interface. The ESP8266 serves the HTML in `Day2Page.h`. The file `owner.html` contains that exact HTML and expects the ESP8266 endpoints on the same host.

## Example request 7

![Three simulated views of request 7 showing the decision buttons, target and final result](request-7.png)

These views use the original `render()` function with simulated JSON data. The owner approves request 7, reads the target of 380.0 ≤ RMS < 660.0 ADC counts and presses Start. The example recording passes with an RMS of 540.0 ADC counts.

The [default webpage](../SoundLockESP_Simplified/Day2Page.h) remains in the sketch folder.
