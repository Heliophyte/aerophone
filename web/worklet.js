// Plays blocks of finished sound on the audio thread, and nothing else. The page
// hands this function to an AudioWorklet.
function registerPlayer() {
  const primed = 4;      // blocks in hand before it starts, or starts again
  const soft = 1 / 240;  // 5 ms, for the edges of a silence nobody planned

  registerProcessor('player', class extends AudioWorkletProcessor {
    constructor() {
      super();
      this.queue = [], this.at = 0;
      this.playing = false, this.resting = true;
      this.gain = 0, this.left = 0, this.right = 0;
      this.port.onmessage = ({ data }) => {
        if (data.postMessage) {  // the way to the engines
          this.source = data;
          data.onmessage = event => this.hear(event.data);
          data.postMessage('here');
        } else if (data === 'flush') {
          while (this.queue.length) this.giveBack();
          this.playing = false, this.resting = true;
        }
      };
    }
    hear(data) {
      if (data === 'rest') return void (this.resting = true);
      this.resting = false;
      this.queue.push(new Float32Array(data));
      if (this.queue.length >= primed) this.playing = true;
    }
    giveBack() {
      const block = this.queue.shift().buffer;
      this.at = 0;
      this.source.postMessage(block, [block]);
    }
    process(inputs, [[left, right = left]]) {
      for (let i = 0; i < left.length; ++i) {
        if (this.playing && !this.queue.length) {
          if (!this.resting) this.source.postMessage('dry');
          this.playing = this.resting = false;
          this.gain = 0;
        }
        if (this.playing) {
          const block = this.queue[0];
          if (this.gain < 1) this.gain = Math.min(1, this.gain + soft);
          this.left = this.gain * block[this.at++], this.right = this.gain * block[this.at++];
          if (this.at === block.length) this.giveBack();
        } else {
          this.left *= 0.98, this.right *= 0.98;
        }
        left[i] = this.left, right[i] = this.right;
      }
      return true;
    }
  });
}
