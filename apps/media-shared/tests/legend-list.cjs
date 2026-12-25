// A stand-in for @legendapp/list in Node tests: it renders every item, so a
// test can read and press each cell. The release bundle uses the pinned
// 4.0.0-next.9 package; its behaviour on the QNX host is react-native-qnx
// N24's grid check, not something a Node test can show.
module.exports = function createLegendList(React) {
  /** Every props object a list rendered with, newest last. */
  const renders = [];
  function LegendList(props) {
    renders.push(props);
    const {data, renderItem, keyExtractor} = props;
    return React.createElement(
      'LegendList',
      {recycleItems: props.recycleItems, estimatedItemSize: props.estimatedItemSize},
      data.map((item, index) =>
        React.createElement(React.Fragment, {key: keyExtractor(item, index)}, renderItem({item, index}))
      )
    );
  }
  return {LegendList, renders};
};
